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

// RA3HealCrateCollideOld.inl -- what a crate did before 1.12's was read: Command & Conquer 3's, and Red Alert 3's
// with GGC_RA3_CRATE_PICKUP_OLD=1 (who may have it) or GGC_RA3_CRATE_EFFECT_OLD=1 (what it does).
// Included by RA3HealCrateCollide.cpp.

#pragma once

//-------------------------------------------------------------------------------------------------
Bool RA3HealCrateCollide::executeCrateBehaviorOld(Object *other)
{
	const RA3HealCrateCollideModuleData *d = getRA3HealCrateCollideModuleData();
	if (d->m_range <= 0.0f)
	{
		if (BodyModuleInterface *body = other->getBodyModule())
			other->attemptHealing(body->getMaxHealth(), getObject());
	}
	else
	{
		PartitionFilterAlive filterAlive;
		PartitionFilterSameMapStatus filterMapStatus(other);
		PartitionFilter *filters[] = { &filterAlive, &filterMapStatus, nullptr };
		ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(getObject()->getPosition(), d->m_range, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *u = iter->first(); u; u = iter->next())
		{
			if (d->m_filter.isSet() ? !d->m_filter.matches(u, other) : (other->getRelationship(u) != ALLIES))
				continue;
			if (BodyModuleInterface *body = u->getBodyModule())
				u->attemptHealing(body->getMaxHealth(), getObject());
		}
	}

	if (d->m_executeAudioEvent.isEmpty() && TheAudio != nullptr)
	{
		AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_crateHeal;
		soundToPlay.setPosition(other->getPosition());
		TheAudio->addAudioEvent(&soundToPlay);
	}

	return TRUE;
}
