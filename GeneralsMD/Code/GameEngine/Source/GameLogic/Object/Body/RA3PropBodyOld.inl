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

// RA3PropBodyOld.inl -- a prop that is hurt like a unit: Command & Conquer 3's, and with GGC_RA3_PROP_DIE_ONLY_OLD,
// GGC_RA3_PROPBODY_OLD or GGC_RA3_PROJ_BODY_OLD=1. Included by RA3PropBody.cpp.

#pragma once

void RA3PropBody::attemptDamageOld(DamageInfo *damageInfo)
{
	validateArmorAndDamageFX();

	if (damageInfo == nullptr || m_indestructible)
		return;

	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;

	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return;

	if (!damageInfo->in.m_kill && ra3PropBodyKillOnlyOn(obj))
	{
		damageInfo->out.m_noEffect = TRUE;
		return;
	}

	if (damageInfo->in.m_damageType == DAMAGE_HEALING && !damageInfo->in.m_kill)
	{
		attemptHealing(damageInfo);
		return;
	}

	Object *damager = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	if (damager)
		damageInfo->in.m_sourceTemplate = damager->getTemplate();

	Real amount = damageInfo->in.m_kill ? m_currentHealth :
		RA3ActiveBody::computeArmorStep(obj, m_curArmor, damageInfo->in, FALSE);
	if (!damageInfo->in.m_kill && damageInfo->in.m_damageType != DAMAGE_UNRESISTABLE)
		amount *= m_damageScalar;

	Bool damageFxDone = FALSE;
	if (amount > 0.0f || damageInfo->in.m_kill)
	{
		const BodyDamageType oldState = m_curDamageState;
		internalChangeHealth(-amount);

		damageInfo->out.m_actualDamageDealt = amount;
		damageInfo->out.m_actualDamageClipped = m_prevHealth - m_currentHealth;

		m_lastDamageInfo = *damageInfo;
		m_lastDamageCleared = FALSE;
		m_lastDamageTimestamp = TheGameLogic->getFrame();

		if (m_lastDamageInfo.in.m_sourceID != INVALID_ID)
		{
			if (Object *srcObj = TheGameLogic->findObjectByID(m_lastDamageInfo.in.m_sourceID))
			{
				Player *srcPlayer = srcObj->getControllingPlayer();
				obj->getControllingPlayer()->setAttackedBy(srcPlayer->getPlayerIndex());
			}
		}

		if (m_currentHealth < m_prevHealth)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onDamage(damageInfo);
			RA3HitReactionBehavior::ra3HitReaction(obj, damageInfo);
		}

		if (m_curDamageState != oldState)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onBodyDamageStateChange(damageInfo, oldState, m_curDamageState);
		}

		const char *hitLifeOld = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
		if (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(hitLifeOld != nullptr && hitLifeOld[0] == '1'))
		{
			doDamageFX(damageInfo);
			damageFxDone = TRUE;
		}

		if (m_currentHealth <= 0.0f && m_prevHealth > 0.0f)
		{
			if (damager)
				damager->scoreTheKill(obj);
			obj->onDie(damageInfo);
		}
	}

	if (!damageFxDone)
		doDamageFX(damageInfo);
}
