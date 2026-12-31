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

// RA3ActiveBodyOld.inl -- what RA3ActiveBody did before it was read from 1.12: only CSE_RA3_RETALIATE_OLD=1 gets here.
// To be deleted with the switch. Included by RA3ActiveBody.cpp, in its unnamed namespace.

#pragma once

Bool shouldRetaliateAgainstOld(Object *obj, Object *damager)
{
	if (damager == nullptr)
		return FALSE;
	if (damager->isAirborneTarget())
		return FALSE;
	if (damager->getRelationship(obj) != ENEMIES)
		return FALSE;
	const Real distSqr = ThePartitionManager->getDistanceSquared(obj, damager, FROM_BOUNDINGSPHERE_2D);
	if (distSqr > sqr(TheAI->getAiData()->m_maxRetaliateDistance))
		return FALSE;
	if (obj->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN)
		return FALSE;
	if (obj->isKindOf(KINDOF_DRONE))
		return FALSE;
	return TRUE;
}

Bool shouldRetaliateOld(Object *obj)
{
	if (obj->isKindOf(KINDOF_CANNOT_RETALIATE) || obj->isKindOf(KINDOF_IMMOBILE) || obj->isKindOf(KINDOF_DRONE))
		return FALSE;
	AIUpdateInterface *ai = obj->getAI();
	if (!ai || !ai->isIdle())
		return FALSE;
	if (TheGlobalData->m_ra3Only && (RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE ||
	                                 RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION))
		return FALSE;
	if (obj->getStatusBits().test(OBJECT_STATUS_STEALTHED) && !obj->getStatusBits().test(OBJECT_STATUS_DETECTED))
		return FALSE;
	if (obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		return FALSE;
	return TRUE;
}

void retaliateOld(Object *obj, Object *damager)
{
	Player *controllingPlayer = obj->getControllingPlayer();
	if (controllingPlayer && controllingPlayer->isLogicalRetaliationModeEnabled() && controllingPlayer->getPlayerType() == PLAYER_HUMAN)
	{
		if (shouldRetaliateAgainstOld(obj, damager))
		{
			PartitionFilterPlayerAffiliation f1(controllingPlayer, ALLOW_ALLIES, true);
			PartitionFilterOnMap filterMapStatus;
			PartitionFilter *filters[] = { &f1, &filterMapStatus, nullptr };

			const Real distance = TheAI->getAiData()->m_retaliateFriendsRadius + obj->getGeometryInfo().getBoundingCircleRadius();
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), distance, FROM_CENTER_2D, filters, ITER_FASTEST);
			MemoryPoolObjectHolder hold(iter);
			for (Object *them = iter->first(); them; them = iter->next())
			{
				if (!shouldRetaliateOld(them))
					continue;
				AIUpdateInterface *ai = them->getAI();
				if (ai == nullptr || them->isKindOf(KINDOF_IMMOBILE))
					continue;
				const CanAttackResult result = them->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, damager, CMD_FROM_AI);
				if (result == ATTACKRESULT_POSSIBLE_AFTER_MOVING || result == ATTACKRESULT_POSSIBLE)
				{
					if (RA3AIUpdateInterface::fromAI(ai)->ra3StancesApply() && RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE)
					{
						RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry(RA3AIUpdateInterface::ra3DupModuleOn("CSE_RA3_DUPCMD_MOD_RETAL_OLD"));
						ai->aiAttackObject(damager, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					}
					else
					{
						ai->aiGuardRetaliate(damager, them->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					}
				}
			}
		}
	}
}
