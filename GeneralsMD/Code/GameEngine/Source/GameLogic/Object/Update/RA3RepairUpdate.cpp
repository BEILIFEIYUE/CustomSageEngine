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
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageEnums.h"	// (rules 4, E134: KindOf ACTIVATE_AFTER_UNPACK in the current game's table)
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
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <cmath>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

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

const char *RA3RepairUpdate::toggle()
{
	Object *obj = getObject();
	if (m_active)
	{
		if (!getRA3RepairUpdateModuleData()->m_toggleable)
			return "it cannot be stopped";
		stop();
		return nullptr;
	}
	if (m_forbidden)
		return "red alert";
	BodyModuleInterface *body = obj->getBodyModule();
	if (!body || obj->isEffectivelyDead())
		return "no body";
	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return "not finished, or being sold";
	if (body->getHealth() >= body->getMaxHealth())
		return "not damaged";
	Player *player = obj->getControllingPlayer();
	if (!player)
		return "no player";
	// (0x006F52E0: costPercent[state] / 100 * (1 - curHealth / maxHealth) * buildCost under !GGC_RA3_REPAIR_SPEED_OLD)
	static auto ra3RepairSpeedOn = []() -> Bool
	{
		if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
			return FALSE;
		const char *v = GGC_LOGIC_ENV("GGC_RA3_REPAIR_SPEED_OLD");
		return !(v && v[0] == '1');
	};
	Int state = 0;
	switch (body->getDamageState())
	{
		case BODY_PRISTINE: state = 0; break;
		case BODY_DAMAGED: state = 1; break;
		case BODY_REALLYDAMAGED: state = 2; break;
		default: state = 3; break;
	}
	const Real buildCost = (Real)obj->getTemplate()->calcCostToBuild(player);
	const Real pct = getRA3RepairUpdateModuleData()->m_costPercent[state] / 100.0f;
	if (ra3RepairSpeedOn() && body->getMaxHealth() > 0.0f)
	{
		const Real missingFrac = 1.0f - (body->getHealth() / body->getMaxHealth());
		m_cost = (Int)(pct * missingFrac * buildCost);
	}
	else
	{
		m_cost = REAL_TO_INT_FLOOR(buildCost * pct);
	}
	m_owed = 0;
	m_pendingHeal = 0.0f;
	m_active = TRUE;
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDERGOING_REPAIR));
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	// (R6.9 (3)) the announcer: repairing (its EvaEventArray)
	if (TheEva)
		RA3Eva::get()->playRA3Of(obj->getTemplate(), "repairingOwner", player);
	return nullptr;
}

DisabledMaskType RA3RepairUpdate::getDisabledTypesToProcess() const
{
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
	{
		const char *v = GGC_LOGIC_ENV("GGC_RA3_REPAIR_SPEED_OLD");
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
}

UpdateSleepTime RA3RepairUpdate::update()
{
	if (!m_active)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	BodyModuleInterface *body = obj->getBodyModule();
	Player *player = obj->getControllingPlayer();
	if (!body || !player || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_SOLD))
	{
		stop();
		return UPDATE_SLEEP_FOREVER;
	}
	const Real maxHealth = body->getMaxHealth();
	if (maxHealth <= 0 || body->getHealth() >= maxHealth)
	{
		stop();
		return UPDATE_SLEEP_FOREVER;
	}
	const char *repairOld = GGC_LOGIC_ENV("GGC_RA3_REPAIR_SPEED_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(repairOld && repairOld[0] == '1'))
	{
		// Retail 0x00772480: accumulate credit debt and pending HP per frame; only apply healing when >= 1 credit is withdrawn
		// (or when m_cost == 0 / reaching full health).
		const Real curHealth = body->getHealth();
		const Real share = getRA3RepairUpdateModuleData()->m_healPerSecond / LOGICFRAMES_PER_SECOND / maxHealth;
		const Real curRatio = curHealth / maxHealth;
		const Bool finishes = (curRatio + share >= 1.0f);
		const Real effShare = finishes ? (1.0f - curRatio) : share;
		if (m_cost <= 0)
		{
			obj->attemptHealing(effShare * maxHealth, obj);
		}
		else
		{
			m_owed += (Real)m_cost * effShare;
			m_pendingHeal += maxHealth * effShare;
			const UnsignedInt take = (UnsignedInt)floorf(m_owed);
			if (take > 0)
			{
				const UnsignedInt avail = player->getMoney()->countMoney();
				const UnsignedInt pay = avail < take ? avail : take;
				if (pay > 0 && m_owed > 0.0f)
				{
					const Real frac = (Real)pay / m_owed;
					const Real healNow = frac * m_pendingHeal;
					player->getMoney()->withdraw(pay, FALSE);
					m_owed -= (Real)pay;
					m_pendingHeal -= healNow;
					obj->attemptHealing(healNow, obj);
				}
			}
			else if (finishes && m_pendingHeal > 0.0f)
			{
				const Real healNow = m_pendingHeal;
				m_owed = 0.0f;
				m_pendingHeal = 0.0f;
				obj->attemptHealing(healNow, obj);
			}
		}
		if (body->getHealth() >= maxHealth)
		{
			stop();
			return UPDATE_SLEEP_FOREVER;
		}
		return UPDATE_SLEEP_NONE;
	}
	// this frame's share of its health, and of the price; the money taken in whole credits as it adds up
	Real share = getRA3RepairUpdateModuleData()->m_healPerSecond / LOGICFRAMES_PER_SECOND / maxHealth;
	const Real missing = (maxHealth - body->getHealth()) / maxHealth;
	if (share > missing)
		share = missing;
	const Real owed = m_owed + m_cost * share;
	const UnsignedInt take = (UnsignedInt)owed;
	if (take > 0)
	{
		if (player->getMoney()->countMoney() < take)
			return UPDATE_SLEEP_NONE;   // (without the money it waits)
		player->getMoney()->withdraw(take, FALSE);
	}
	m_owed = owed - take;
	obj->attemptHealing(share * maxHealth, obj);
	if (body->getHealth() >= maxHealth)
	{
		stop();
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP_NONE;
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
	* 2: whether a red alert forbids it */
void RA3RepairUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferInt( &m_cost );
	xfer->xferReal( &m_owed );
	if (version >= 2)
		xfer->xferBool( &m_forbidden );
}

void RA3RepairUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
