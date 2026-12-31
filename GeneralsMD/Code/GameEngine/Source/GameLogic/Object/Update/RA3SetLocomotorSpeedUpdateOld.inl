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

// RA3SetLocomotorSpeedUpdateOld.inl -- its update as before (CSE_RA3_SCARED_CAR_OLD=1). Included by RA3SetLocomotorSpeedUpdate.cpp

UpdateSleepTime RA3SetLocomotorSpeedUpdate::ra3OldUpdate()
{
	Object *obj = getObject();
	const RA3SetLocomotorSpeedUpdateModuleData *d = getRA3SetLocomotorSpeedUpdateModuleData();
	if (obj == nullptr || obj->isEffectivelyDead() || d->m_type != 1 || d->m_range <= 0.0f)
		return UPDATE_SLEEP_FOREVER;
	if (!RA3Pathfinder::ra3Rules4Game() || (CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD") && CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD")[0] == '1'))
		return UPDATE_SLEEP_FOREVER;

	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
	if (loco != nullptr)
	{
		const Real topSpeed = loco->getRA3TopSpeed(obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE);
		const Coord3D *myPos = obj->getPosition();
		const Real myOrient = obj->getOrientation();
		const Real halfArc = 0.5f * d->m_visionArc;
		Bool matched = FALSE;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, d->m_range, FROM_CENTER_2D);
		MemoryPoolObjectHolder hold(iter);
		for (Object *other = iter->first(); other != nullptr; other = iter->next())
		{
			if (other == obj || other->isEffectivelyDead())
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(other, obj))
				continue;
			if (d->m_visionArc < TWO_PI - 1e-3f)
			{
				const Real ang = DETMATH_atan2(other->getPosition()->y - myPos->y, other->getPosition()->x - myPos->x);
				Real diff = stdAngleDiff(ang, myOrient);
				if ((Real)fabs(diff) > halfArc)
					continue;
			}
			matched = TRUE;
			break;
		}

		const Real cur = (m_curSpeedCap >= 0.0f) ? m_curSpeedCap : topSpeed;
		const Real target = matched ? std::max(0.1f, d->m_speedToSet) : topSpeed;
		const Real step = d->m_deltaPerUpdate > 0.0f ? d->m_deltaPerUpdate : (Real)fabs(target - cur);
		Real nextSpeed = target;
		if ((Real)fabs(target - cur) > step)
			nextSpeed = cur + (target > cur ? step : -step);
		if (!matched && nextSpeed >= topSpeed - 1e-3f)
		{
			m_curSpeedCap = -1.0f;
			loco->setRA3SpeedCap(-1.0f);
		}
		else
		{
			m_curSpeedCap = std::max(0.1f, nextSpeed);
			loco->setRA3SpeedCap(m_curSpeedCap);
		}
	}
	return UPDATE_SLEEP(std::max<UnsignedInt>(1u, d->m_updatePeriod));
}
