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

// RA3VeterancyCrateCollideOld.inl -- what a crate did before 1.12's was read: Command & Conquer 3's, and Red Alert 3's
// with GGC_RA3_CRATE_PICKUP_OLD=1 (who may have it) or GGC_RA3_CRATE_EFFECT_OLD=1 (what it does).
// Included by RA3VeterancyCrateCollide.cpp.

#pragma once

//-------------------------------------------------------------------------------------------------
Int RA3VeterancyCrateCollide::getLevelsToGainOld() const
{
	const RA3VeterancyCrateCollideModuleData *d = getRA3VeterancyCrateCollideModuleData();
	if (!d || !d->m_addsOwnerVeterancy)
		return 1;
	return (Int)getObject()->getVeterancyLevel();
}

//-------------------------------------------------------------------------------------------------
Bool RA3VeterancyCrateCollide::isValidToExecuteOld(const Object *other) const
{
	const RA3VeterancyCrateCollideModuleData *d = getRA3VeterancyCrateCollideModuleData();
	if (!d)
		return FALSE;
	if (!RA3CrateCollide::isValidToExecute(other))
		return FALSE;
	if (other->isEffectivelyDead())
		return FALSE;
	if (other->isSignificantlyAboveTerrain())
		return FALSE;

	const Int levelsToGain = getLevelsToGain();
	if (levelsToGain <= 0)
		return FALSE;

	const RA3ExperienceTracker *et = RA3ObjectExtension::experienceTracker(other);
	if (!et || !et->isTrainable())
		return FALSE;
	if (!et->canGainExpForLevel(levelsToGain) || (Int)other->getVeterancyLevel() >= d->m_affectsUpToLevel)
		return FALSE;

	if (d->m_isPilot)
	{
		if (other->getControllingPlayer() != getObject()->getControllingPlayer())
			return FALSE;
		if (other->isUsingAirborneLocomotor())
			return FALSE;
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3VeterancyCrateCollide::executeCrateBehaviorOld(Object *other)
{
	AIUpdateInterface *ai = (AIUpdateInterface *)getObject()->getAIUpdateInterface();
	const RA3VeterancyCrateCollideModuleData *md = getRA3VeterancyCrateCollideModuleData();

	if (md->m_isPilot && (!ai || ai->getGoalObject() != other))
		return FALSE;

	const Int levelsToGain = getLevelsToGain();
	const Real range = (Real)md->m_rangeOfEffect;
	if (range == 0.0f)
	{
		if (other != nullptr && RA3ObjectExtension::experienceTracker(other) != nullptr)
			RA3ObjectExtension::experienceTracker(other)->gainExpForLevel(levelsToGain, !md->m_isPilot);
	}
	else
	{
		PartitionFilterSamePlayer othersPlayerFilter(other->getControllingPlayer());
		PartitionFilterSameMapStatus filterMapStatus(other);
		PartitionFilter *filters[] = { &othersPlayerFilter, &filterMapStatus, nullptr };
		ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
			other->getPosition(), range, FROM_CENTER_2D, filters, ITER_FASTEST);
		MemoryPoolObjectHolder hold(iter);

		for (Object *potentialObject = iter->first(); potentialObject; potentialObject = iter->next())
		{
			if (RA3ObjectExtension::experienceTracker(potentialObject) != nullptr &&
			    (Int)potentialObject->getVeterancyLevel() < md->m_affectsUpToLevel)
				RA3ObjectExtension::experienceTracker(potentialObject)->gainExpForLevel(levelsToGain, !md->m_isPilot);
		}
	}

	if (md->m_isPilot)
		RA3Scripts::transferObjectName(getObject()->getName(), other);

	return TRUE;
}
