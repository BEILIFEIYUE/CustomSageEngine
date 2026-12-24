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

// ---------------------------------------------------------------------------
// RA3ExperienceTracker.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// ExperienceTracker & DelayedExperienceLevelGrantSystem (retail 0x007437E0 /
// 0x006DCD20 / 0x00743920 / 0x004DB240 / 0x004DE030).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3ExperienceTracker.h"

#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/SageEnums.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ExperienceLevelTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>
#include <vector>

namespace
{

struct PendingGrant
{
	UnsignedInt seq = 0;
	ObjectID id = INVALID_ID;
	Int oldLevel = 0;
	Int newLevel = 0;
	Bool feedback = FALSE;
};

std::vector<PendingGrant> s_pendingGrants;
UnsignedInt s_nextGrantSeq = 0;
Bool s_grantsUnsorted = FALSE;

VeterancyLevel clampToEngineLevel(Int levelIndex)
{
	if (levelIndex < (Int)LEVEL_REGULAR)
		return LEVEL_REGULAR;
	if (levelIndex > (Int)LEVEL_LAST)
		return LEVEL_LAST;
	return (VeterancyLevel)levelIndex;
}

void applyTemplateModelConditions(Object *obj, const RA3ExperienceLevelTemplate *tmpl, Bool on)
{
	if (!obj || !tmpl || tmpl->getModelConditions().empty())
		return;
	const Sage::EnumName *mcNames =
		(tmpl->getGame() == Sage::Game::Uprising) ? Sage::Enums::Uprising::ModelConditionNames
		: (tmpl->getGame() == Sage::Game::RedAlert3) ? Sage::Enums::RedAlert3::ModelConditionNames
		: (tmpl->getGame() == Sage::Game::TiberianTwilight) ? Sage::Enums::TiberianTwilight::ModelConditionNames
		: Sage::ModelConditionNames;
	const std::vector<UnsignedInt> &words = tmpl->getModelConditions();
	for (size_t w = 0; w < words.size(); ++w)
	{
		if (!words[w])
			continue;
		for (Int b = 0; b < 32; ++b)
		{
			if (!((words[w] >> b) & 1u))
				continue;
			if (const char *mcName = Sage::enumName(mcNames, (Int)(w * 32 + b)))
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(mcName);
				if (bit >= 0)
				{
					if (on)
						obj->setModelConditionState((ModelConditionFlagType)bit);
					else
						obj->clearModelConditionState((ModelConditionFlagType)bit);
				}
			}
		}
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3ExperienceTracker::floatXPOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_VET_FLOAT_XP_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3ExperienceTracker::grantDeferOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_VET_GRANT_DEFER_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::queueGrant(const Object *obj, VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback)
{
	if (!obj)
		return;
	PendingGrant g;
	g.seq = s_nextGrantSeq++;
	g.id = obj->getID();
	g.oldLevel = (Int)oldLevel;
	g.newLevel = (Int)newLevel;
	g.feedback = provideFeedback;
	s_pendingGrants.push_back(g);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::applyLevelGrant(Object *obj, Int oldRank, Int newRank, Bool provideFeedback, Bool isDeferredFlush)
{
	if (!obj)
		return;
	const ThingTemplate *tt = obj->getTemplate();
	const Bool isSP = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
	const std::vector<const RA3ExperienceLevelTemplate *> *levels =
		TheRA3ExperienceLevelStore ? TheRA3ExperienceLevelStore->findLevelsForTemplate(tt) : nullptr;
	SageAttributeModifierPool *pool = RA3ObjectExtension::attributeModifierPool(obj);

	if (levels && !levels->empty())
	{
		for (const RA3ExperienceLevelTemplate *lt : *levels)
		{
			if (!lt)
				continue;
			if (isSP ? lt->isMultiPlayerOnly() : lt->isSinglePlayerOnly())
				continue;
			const Bool active = (lt->getRank() <= newRank);
			if (pool)
			{
				for (const AsciiString &modName : lt->getModifierNames())
				{
					const Bool hasNow = pool->hasModifier(modName);
					if (active && !hasNow)
						pool->add(modName);
					else if (!active && hasNow)
						pool->remove(modName);
				}
			}
			if (TheRA3UpgradeCenter)
			{
				for (const AsciiString &upgName : lt->getUpgradeNames())
				{
					if (const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter->findUpgrade(upgName))
					{
						if (active && !RA3ObjectExtension::hasUpgrade(obj, ut))
							RA3ObjectExtension::giveUpgrade(obj, ut);
						else if (!active && lt->getRank() <= oldRank && RA3ObjectExtension::hasUpgrade(obj, ut))
							RA3ObjectExtension::removeUpgrade(obj, ut);
					}
				}
			}
			if (active)
				applyTemplateModelConditions(obj, lt, TRUE);
			else if (lt->getRank() <= oldRank)
				applyTemplateModelConditions(obj, lt, FALSE);
		}
	}
	else if (pool)
	{
		pool->onVeterancyLevelChanged(newRank - 1);
	}

	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (provideFeedback && newRank > oldRank && (!isDeferredFlush || now >= 10))
	{
		if (TheEva)
			RA3Eva::get()->playRA3Of(tt, "promotedOwner", obj->getControllingPlayer());

		if (TheRA3ExperienceLevelStore)
		{
			if (const RA3ExperienceLevelTemplate *granted = TheRA3ExperienceLevelStore->findLevelByRank(tt, newRank, isSP))
			{
				if (granted->getLevelUpFX())
					SageFXListStore::playFXListById(granted->getLevelUpFX(), obj->getPosition(), obj->getTransformMatrix(), obj, nullptr, nullptr);

				if (now >= 10)
				{
					const Int leveledBit = ModelConditionFlags::getSingleBitFromName("LEVELED");
					if (leveledBit >= 0)
						RA3WeaponStatuses::setTimedCondition(obj, leveledBit, now + (UnsignedInt)(3 * LOGICFRAMES_PER_SECOND));
				}

				if (granted->hasLevelUpTint())
				{
					if (Drawable *draw = obj->getDrawable())
					{
						const RA3ExperienceLevelTemplate::TintColorInfo &tc = granted->getLevelUpTint();
						const UnsignedInt preF = (UnsignedInt)(tc.preColorTime * LOGICFRAMES_PER_SECOND);
						const UnsignedInt postF = (UnsignedInt)(tc.postColorTime * LOGICFRAMES_PER_SECOND);
						const UnsignedInt susF = (UnsignedInt)(tc.sustainedColorTime * LOGICFRAMES_PER_SECOND);
						draw->flashAsSelected(&tc.color);
						(void)preF;
						(void)postF;
						(void)susF;
					}
				}
			}
		}
	}

	if (RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker(obj))
		tracker->m_awardLevel = newRank - 1;
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::flushGrants()
{
	if (s_pendingGrants.empty())
		return;
	if (s_grantsUnsorted)
	{
		std::stable_sort(s_pendingGrants.begin(), s_pendingGrants.end(),
			[](const PendingGrant &a, const PendingGrant &b) { return a.seq < b.seq; });
		s_grantsUnsorted = FALSE;
	}
	for (size_t i = 0; i < s_pendingGrants.size(); ++i)
	{
		const PendingGrant g = s_pendingGrants[i];
		Object *obj = TheGameLogic->findObjectByID(g.id);
		if (!obj || obj->isEffectivelyDead() || obj->isDestroyed())
			continue;
		applyLevelGrant(obj, g.oldLevel + 1, g.newLevel + 1, g.feedback, TRUE);
	}
	s_pendingGrants.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::resetGrants()
{
	s_pendingGrants.clear();
	s_nextGrantSeq = 0;
	s_grantsUnsorted = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::xferRA3State(Xfer *xfer, Object *obj)
{
	RA3ExperienceTracker *t = obj ? RA3ObjectExtension::experienceTracker(obj) : nullptr;
	Real xp = t ? (floatXPOn() ? t->m_currentExperienceFloat : (Real)t->m_currentExperience) : 0.0f;
	Int award = t ? t->m_awardLevel : -1;
	xfer->xferReal(&xp);
	xfer->xferInt(&award);

	std::vector<PendingGrant> mine;
	if (xfer->getXferMode() != XFER_LOAD && obj)
	{
		for (const PendingGrant &g : s_pendingGrants)
			if (g.id == obj->getID())
				mine.push_back(g);
	}
	UnsignedShort count = (UnsignedShort)mine.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		mine.assign(count, PendingGrant());
	for (PendingGrant &g : mine)
	{
		xfer->xferUnsignedInt(&g.seq);
		xfer->xferInt(&g.oldLevel);
		xfer->xferInt(&g.newLevel);
		xfer->xferBool(&g.feedback);
	}
	if (xfer->getXferMode() == XFER_LOAD)
	{
		if (t)
		{
			t->m_currentExperienceFloat = xp;
			t->m_awardLevel = award;
		}
		for (PendingGrant &g : mine)
		{
			g.id = obj ? obj->getID() : INVALID_ID;
			s_pendingGrants.push_back(g);
			s_grantsUnsorted = TRUE;
			if (g.seq >= s_nextGrantSeq)
				s_nextGrantSeq = g.seq + 1;
		}
	}
}

//-------------------------------------------------------------------------------------------------
RA3ExperienceTracker::RA3ExperienceTracker(Object *parent)
	: m_parent(parent),
	  m_currentLevel(LEVEL_REGULAR),
	  m_currentRank(1),
	  m_currentExperience(0),
	  m_currentExperienceFloat(0.0f),
	  m_awardLevel(-1),
	  m_experienceSink(INVALID_ID),
	  m_experienceScalar(1.0f),
	  m_isTrainable(FALSE)
{
	resetTrainable();
	if (floatXPOn())
	{
		m_currentExperienceFloat = (Real)getRankOneStartExperience();
		m_currentExperience = (Int)m_currentExperienceFloat;
	}
	if (grantDeferOn() && !(TheGameState && TheGameState->isInLoadGame()))
		queueGrant(parent, LEVEL_REGULAR, LEVEL_REGULAR, FALSE);
}

//-------------------------------------------------------------------------------------------------
RA3ExperienceTracker::~RA3ExperienceTracker()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::resetTrainable()
{
	const ThingTemplate *tt = m_parent ? m_parent->getTemplate() : nullptr;
	m_isTrainable = tt && RA3GameObjectTemplate::of(tt).isTrainable() && TheRA3ExperienceLevelStore &&
		TheRA3ExperienceLevelStore->findLevelsForTemplate(tt) != nullptr;
}

//-------------------------------------------------------------------------------------------------
Int RA3ExperienceTracker::getRankOneStartExperience() const
{
	if (!m_parent || !m_parent->getTemplate())
		return 0;
	if (TheRA3ExperienceLevelStore)
	{
		const Bool isSP = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
		if (const RA3ExperienceLevelTemplate *r1 = TheRA3ExperienceLevelStore->findLevelByRank(m_parent->getTemplate(), 1, isSP))
			return r1->getRequiredExperience();
	}
	return 0;
}

//-------------------------------------------------------------------------------------------------
Int RA3ExperienceTracker::computeVetLevelCap() const
{
	if (!m_parent || !m_parent->getTemplate() || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return -1;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_VET_MISSING_RANK_OLD");
	if (old != nullptr && old[0] == '1')
		return -1;

	Int levels = 0;
	if (TheRA3ExperienceLevelStore)
	{
		const Bool isSP = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
		levels = TheRA3ExperienceLevelStore->countContiguousRanks(m_parent->getTemplate(), isSP);
	}
	if (levels <= 0)
		return -1;
	return levels - 1;
}

//-------------------------------------------------------------------------------------------------
Int RA3ExperienceTracker::getRequiredExperienceForLevel(Int levelIndex) const
{
	if (!m_parent || !m_parent->getTemplate())
		return 0;
	if (levelIndex <= 0)
		return 0;
	if (TheRA3ExperienceLevelStore)
	{
		const Bool isSP = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
		if (const RA3ExperienceLevelTemplate *lt = TheRA3ExperienceLevelStore->findLevelByRank(m_parent->getTemplate(), levelIndex + 1, isSP))
			return lt->getRequiredExperience();
	}
	return 0x7FFFFFFF;
}

//-------------------------------------------------------------------------------------------------
Int RA3ExperienceTracker::getAwardValueForLevel(Int levelIndex) const
{
	if (!m_parent || !m_parent->getTemplate() || levelIndex < 0)
		return 0;
	if (TheRA3ExperienceLevelStore)
	{
		const Bool isSP = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
		if (const RA3ExperienceLevelTemplate *lt = TheRA3ExperienceLevelStore->findLevelByRank(m_parent->getTemplate(), levelIndex + 1, isSP))
			return lt->getExperienceAward();
	}
	return 0;
}

//-------------------------------------------------------------------------------------------------
Int RA3ExperienceTracker::computeHighestLevelForXP(Int xp) const
{
	if (!m_parent || !m_parent->getTemplate())
		return 0;
	const Int cap = computeVetLevelCap();
	if (TheRA3ExperienceLevelStore && TheRA3ExperienceLevelStore->findLevelsForTemplate(m_parent->getTemplate()) != nullptr)
	{
		const Bool isSP = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
		Int rank = 1;
		while (const RA3ExperienceLevelTemplate *next = TheRA3ExperienceLevelStore->findNextLevel(m_parent->getTemplate(), rank, isSP))
		{
			if (cap >= 0 && (next->getRank() - 1) > cap)
				break;
			if (xp < next->getRequiredExperience())
				break;
			rank = next->getRank();
		}
		Int lvl = rank - 1;
		if (cap < 0 && lvl > (Int)LEVEL_LAST)
			lvl = (Int)LEVEL_LAST;
		return lvl;
	}

	return 0;
}

//-------------------------------------------------------------------------------------------------
Int RA3ExperienceTracker::getExperienceValue(const Object *killer) const
{
	if (!killer || !m_parent)
		return 0;
	if (killer->getRelationship(m_parent) == ALLIES)
		return 0;
	if (grantDeferOn())
		return m_awardLevel < 0 ? 0 : getAwardValueForLevel(m_awardLevel);
	return getAwardValueForLevel(m_currentRank - 1);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::setMinVeterancyLevel(VeterancyLevel newLevel, Bool provideFeedback)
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

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::setVeterancyLevel(VeterancyLevel newLevel, Bool provideFeedback)
{
	Int targetIdx = (Int)newLevel;
	const Int cap = computeVetLevelCap();
	if (cap >= 0 && targetIdx > cap)
		targetIdx = cap;
	if ((m_currentRank - 1) != targetIdx)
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

//-------------------------------------------------------------------------------------------------
Bool RA3ExperienceTracker::gainExpForLevel(Int levelsToGain, Bool canScaleForBonus)
{
	Int newIdx = (m_currentRank - 1) + levelsToGain;
	if (newIdx > (Int)LEVEL_LAST)
		newIdx = (Int)LEVEL_LAST;
	const Int cap = computeVetLevelCap();
	if (cap >= 0 && newIdx > cap)
		newIdx = cap;
	if (newIdx > (m_currentRank - 1))
	{
		const Int needed = getRequiredExperienceForLevel(newIdx) - m_currentExperience;
		addExperiencePoints(needed, canScaleForBonus);
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ExperienceTracker::canGainExpForLevel(Int levelsToGain) const
{
	Int newIdx = (m_currentRank - 1) + levelsToGain;
	if (newIdx > (Int)LEVEL_LAST)
		newIdx = (Int)LEVEL_LAST;
	const Int cap = computeVetLevelCap();
	if (cap >= 0 && newIdx > cap)
		newIdx = cap;
	return newIdx > (m_currentRank - 1);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::addExperiencePoints(Int experienceGain, Bool canScaleForBonus)
{
	if (floatXPOn())
	{
		addExperienceFloat((Real)experienceGain, canScaleForBonus);
		return;
	}

	if (m_experienceSink != INVALID_ID)
	{
		if (Object *sinkObj = TheGameLogic->findObjectByID(m_experienceSink))
		{
			if (RA3ExperienceTracker *sinkTracker = RA3ObjectExtension::experienceTracker(sinkObj))
				sinkTracker->addExperiencePoints((Int)(experienceGain * m_experienceScalar), canScaleForBonus);
			return;
		}
	}

	if (!isTrainable())
		return;

	const VeterancyLevel oldLevel = m_currentLevel;
	const Int oldIdx = m_currentRank - 1;
	Int amountToGain = experienceGain;
	if (canScaleForBonus)
		amountToGain = (Int)(amountToGain * m_experienceScalar);

	m_currentExperience += amountToGain;
	m_currentExperienceFloat = (Real)m_currentExperience;

	const Int newIdx = computeHighestLevelForXP(m_currentExperience);
	m_currentRank = newIdx + 1;
	m_currentLevel = clampToEngineLevel(newIdx);

	if (oldIdx != newIdx && m_parent)
		m_parent->onVeterancyLevelChanged(oldLevel, m_currentLevel);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::addExperienceFloat(Real experienceGain, Bool canScaleForBonus)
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
void RA3ExperienceTracker::setExperienceAndLevel(Int experienceIn, Bool provideFeedback)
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
void RA3ExperienceTracker::setExperienceAndRaiseLevel(Int experience)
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
void RA3ExperienceTracker::resetToRankOne()
{
	const VeterancyLevel oldLevel = m_currentLevel;
	const Int oldRank = m_currentRank;
	m_experienceScalar = 1.0f;
	m_currentRank = 1;
	m_currentLevel = LEVEL_REGULAR;
	m_currentExperienceFloat = floatXPOn() ? (Real)getRankOneStartExperience() : 0.0f;
	m_currentExperience = (Int)m_currentExperienceFloat;
	if (oldRank != 1 && m_parent)
		m_parent->onVeterancyLevelChanged(oldLevel, m_currentLevel, TRUE);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::transferExperienceFrom(const RA3ExperienceTracker *src, Bool provideFeedback)
{
	if (!src || !isTrainable())
		return;
	m_experienceScalar = src->m_experienceScalar;
	const VeterancyLevel oldLevel = m_currentLevel;
	const Int oldIdx = m_currentRank - 1;
	if (floatXPOn())
	{
		m_currentExperienceFloat = src->m_currentExperienceFloat;
		m_currentExperience = (Int)m_currentExperienceFloat;
	}
	else
	{
		m_currentExperience = src->m_currentExperience;
		m_currentExperienceFloat = (Real)m_currentExperience;
	}

	Int newIdx = computeHighestLevelForXP(m_currentExperience);
	if (newIdx < (src->m_currentRank - 1))
		newIdx = src->m_currentRank - 1;
	const Int cap = computeVetLevelCap();
	if (cap >= 0 && newIdx > cap)
		newIdx = cap;

	m_currentRank = newIdx + 1;
	m_currentLevel = clampToEngineLevel(newIdx);

	if (oldIdx != newIdx && m_parent)
		m_parent->onVeterancyLevelChanged(oldLevel, m_currentLevel, provideFeedback);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::crc(Xfer *xfer)
{
	xfer->xferInt(&m_currentExperience);
	xfer->xferUser(&m_currentLevel, sizeof(VeterancyLevel));
	if (floatXPOn())
		xfer->xferReal(&m_currentExperienceFloat);
#if !RETAIL_COMPATIBLE_CRC
	xfer->xferBool(&m_isTrainable);
#endif
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	xfer->xferUser(&m_currentLevel, sizeof(VeterancyLevel));
	xfer->xferInt(&m_currentRank);
	xfer->xferInt(&m_currentExperience);
	xfer->xferReal(&m_currentExperienceFloat);
	xfer->xferInt(&m_awardLevel);
	xfer->xferObjectID(&m_experienceSink);
	xfer->xferReal(&m_experienceScalar);
	xfer->xferBool(&m_isTrainable);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::loadPostProcess()
{
}
