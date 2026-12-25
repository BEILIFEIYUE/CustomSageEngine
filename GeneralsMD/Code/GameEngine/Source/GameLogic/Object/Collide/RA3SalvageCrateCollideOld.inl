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

// RA3SalvageCrateCollideOld.inl -- what a crate did before 1.12's was read: Command & Conquer 3's, and Red Alert 3's
// with GGC_RA3_CRATE_PICKUP_OLD=1 (who may have it) or GGC_RA3_CRATE_EFFECT_OLD=1 (what it does).
// Included by RA3SalvageCrateCollide.cpp.

#pragma once

//-------------------------------------------------------------------------------------------------
Bool RA3SalvageCrateCollide::isValidToExecuteOld(const Object *other) const
{
	if (!RA3CrateCollide::isValidToExecute(other))
		return FALSE;

	const RA3SalvageCrateCollideModuleData *md = getRA3SalvageCrateCollideModuleData();
	if (md && !md->m_allowAIPickup && other->getControllingPlayer() && other->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN)
		return FALSE;

	if ((!md || !md->m_anyUnitPickup) && !other->getTemplate()->isKindOf(KINDOF_SALVAGER))
		return FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SalvageCrateCollide::executeCrateBehaviorOld(Object *other)
{
	const char *crateOld = GGC_LOGIC_ENV("GGC_RA3_CRATE_PARITY_OLD");
	if (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(crateOld != nullptr && crateOld[0] == '1'))
	{
		const RA3SalvageCrateCollideModuleData *md = getRA3SalvageCrateCollideModuleData();
		const Real roll = GameLogicRandomValueReal(0.0f, 1.0f);
		if (roll < md->m_levelChance)
		{
			if (eligibleForLevel(other))
				doLevelGain(other);
		}
		else
		{
			doMoney(other);
			if (TheAudio != nullptr)
			{
				AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_crateMoney;
				soundToPlay.setObjectID(other->getID());
				TheAudio->addAudioEvent(&soundToPlay);
			}
		}
		if (other && other->getControllingPlayer())
			other->getControllingPlayer()->getAcademyStats()->recordSalvageCollected();
		return TRUE;
	}

	if (eligibleForLevel(other) && testLevelChance())
	{
		doLevelGain(other);
	}
	else
	{
		doMoney(other);
		if (TheAudio != nullptr)
		{
			AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_crateMoney;
			soundToPlay.setObjectID(other->getID());
			TheAudio->addAudioEvent(&soundToPlay);
		}
	}

	if (other && other->getControllingPlayer())
		other->getControllingPlayer()->getAcademyStats()->recordSalvageCollected();

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SalvageCrateCollide::eligibleForLevel(Object *other) const
{
	if (other == nullptr || RA3ObjectExtension::experienceTracker(other) == nullptr)
		return FALSE;
	if (RA3ObjectExtension::experienceTracker(other)->getVeterancyLevel() == LEVEL_HEROIC)
		return FALSE;
	if (!RA3ObjectExtension::experienceTracker(other)->isTrainable())
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SalvageCrateCollide::testLevelChance() const
{
	const RA3SalvageCrateCollideModuleData *md = getRA3SalvageCrateCollideModuleData();
	if (md->m_levelChance == 1.0f)
		return TRUE;
	return GameLogicRandomValueReal(0, 1) < md->m_levelChance ? TRUE : FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3SalvageCrateCollide::doLevelGain(Object *other)
{
	if (other && RA3ObjectExtension::experienceTracker(other))
		RA3ObjectExtension::experienceTracker(other)->gainExpForLevel(1);
}
