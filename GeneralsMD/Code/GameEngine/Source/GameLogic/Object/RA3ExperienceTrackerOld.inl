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

// RA3ExperienceTrackerOld.inl -- straight to the highest rank, before 1.12's 743920, 743A10 and 6DCD20 were followed step by step: with
// GGC_RA3_RANK_STEPS_OLD=1, and Command & Conquer 3's. Included by RA3ExperienceTracker.cpp.

#pragma once

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::addExperienceFloatOld(Real experienceGain, Bool canScaleForBonus)
{
	if (m_experienceSink != INVALID_ID)
	{
		if (Object *sinkObj = TheGameLogic->findObjectByID(m_experienceSink))
		{
			if (RA3ExperienceTracker *sinkTracker = RA3ObjectExtension::experienceTracker(sinkObj))
				sinkTracker->addExperienceFloat(experienceGain * m_experienceScalar, canScaleForBonus);
			return;
		}
	}

	if (!isTrainable())
		return;

	const VeterancyLevel oldLevel = m_currentLevel;
	const Int oldIdx = m_currentRank - 1;
	m_currentExperienceFloat += canScaleForBonus ? (experienceGain * m_experienceScalar) : experienceGain;
	m_currentExperience = (Int)m_currentExperienceFloat;

	const Int newIdx = computeHighestLevelForXP(m_currentExperience);
	m_currentRank = newIdx + 1;
	m_currentLevel = clampToEngineLevel(newIdx);

	if (oldIdx != newIdx && m_parent)
		m_parent->onVeterancyLevelChanged(oldLevel, m_currentLevel);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::setExperienceAndLevelOld(Int experienceIn, Bool provideFeedback)
{
	if (m_experienceSink != INVALID_ID)
	{
		if (Object *sinkObj = TheGameLogic->findObjectByID(m_experienceSink))
		{
			if (RA3ExperienceTracker *sinkTracker = RA3ObjectExtension::experienceTracker(sinkObj))
				sinkTracker->setExperienceAndLevel(experienceIn, provideFeedback);
			return;
		}
	}

	if (!isTrainable())
		return;

	const VeterancyLevel oldLevel = m_currentLevel;
	const Int oldIdx = m_currentRank - 1;
	m_currentExperience = experienceIn;
	m_currentExperienceFloat = (Real)experienceIn;

	const Int newIdx = computeHighestLevelForXP(m_currentExperience);
	m_currentRank = newIdx + 1;
	m_currentLevel = clampToEngineLevel(newIdx);

	if (oldIdx != newIdx && m_parent)
		m_parent->onVeterancyLevelChanged(oldLevel, m_currentLevel, provideFeedback);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::setExperienceAndRaiseLevelOld(Int experience)
{
	if (m_experienceSink == INVALID_ID && computeHighestLevelForXP(experience) + 1 < m_currentRank)
	{
		m_currentExperience = experience;
		m_currentExperienceFloat = (Real)experience;
		return;
	}
	setExperienceAndLevel(experience, FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::setMinVeterancyLevelOld(VeterancyLevel newLevel, Bool provideFeedback)
{
	Int targetIdx = (Int)newLevel;
	const Int cap = computeVetLevelCap();
	if (cap >= 0 && targetIdx > cap)
		targetIdx = cap;
	if ((m_currentRank - 1) < targetIdx)
	{
		const VeterancyLevel oldLevel = m_currentLevel;
		m_currentRank = targetIdx + 1;
		m_currentLevel = clampToEngineLevel(targetIdx);
		m_currentExperience = getRequiredExperienceForLevel(targetIdx);
		if (floatXPOn())
			m_currentExperienceFloat = (Real)m_currentExperience;
		if (m_parent)
			m_parent->onVeterancyLevelChanged(oldLevel, m_currentLevel, provideFeedback);
	}
}
