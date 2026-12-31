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

// RA3RepairUpdateOld.inl -- the repair as it was before 12-25

//-------------------------------------------------------------------------------------------------
const char *RA3RepairUpdate::toggleOld()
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
	// (0x006F52E0: costPercent[state] / 100 * (1 - curHealth / maxHealth) * buildCost under !CSE_RA3_REPAIR_SPEED_OLD)
	static auto ra3RepairSpeedOn = []() -> Bool
	{
		if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
			return FALSE;
		const char *v = CSE_LOGIC_ENV("CSE_RA3_REPAIR_SPEED_OLD");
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

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3RepairUpdate::updateOld()
{
	if (!m_active)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	BodyModuleInterface *body = obj->getBodyModule();
	Player *player = payingPlayer();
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
	const char *repairOld = CSE_LOGIC_ENV("CSE_RA3_REPAIR_SPEED_OLD");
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
