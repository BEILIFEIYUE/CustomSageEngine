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
#include "Common/SageGame.h"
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
		: (Sage::sage2PathsOn() && tmpl->getGame() == Sage::Game::TiberiumWars) ? Sage::Enums::TiberiumWars::ModelConditionNames
		: (Sage::sage2PathsOn() && tmpl->getGame() == Sage::Game::KanesWrath) ? Sage::Enums::KanesWrath::ModelConditionNames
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
/// GGC_RA3_RANK_STEPS_OLD=1: straight to the highest rank the points reach, one grant for all of it
static Bool risesByRanks()
{
	return RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RANK_STEPS_OLD"));
}

#include "RA3ExperienceTrackerOld.inl"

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
	// (4DB240, whose one caller is the frame's list, 4DE030) up by one: what that rank gives, and only that. (OpenCNC: down, or over several
	// at once, all of them are looked at)
	const Bool one = newRank - oldRank <= 1 && newRank >= oldRank && risesByRanks();
	// (4DB240, E1) its look is the last thing of a rank gained. GGC_RA3_RANK_LOOK_OLD=1: before the effects
	const Bool lookLast = newRank > oldRank && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RANK_LOOK_OLD"));
	std::vector<const RA3ExperienceLevelTemplate *> looks;

	if (levels && !levels->empty())
	{
		for (const RA3ExperienceLevelTemplate *lt : *levels)
		{
			if (!lt)
				continue;
			if (isSP ? lt->isMultiPlayerOnly() : lt->isSinglePlayerOnly())
				continue;
			if (one && lt->getRank() != newRank)
				continue;
			const Bool active = (lt->getRank() <= newRank);
			// (4D7990, E1) GGC_RA3_RANK_BACK_OLD=1: the ranks kept are given once more
			if (newRank < oldRank && (active || lt->getRank() > oldRank) && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RANK_BACK_OLD")))
				continue;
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
			if (active && lookLast)
				looks.push_back(lt);
			else if (active)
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
	for (const RA3ExperienceLevelTemplate *lt : looks)
		applyTemplateModelConditions(obj, lt, TRUE);
}

//-------------------------------------------------------------------------------------------------
/// (4DE030, E1) every grant of the frame in the order they came, to those that still live, and to a phantom building though it is dead;
/// then the ranks taken back; then the list is empty. (The original keeps those in a list of their own)
void RA3ExperienceTracker::flushGrants()
{
	if (s_grantsUnsorted)		// (loaded: each object brought its own)
	{
		std::stable_sort(s_pendingGrants.begin(), s_pendingGrants.end(),
			[](const PendingGrant &a, const PendingGrant &b) { return a.seq < b.seq; });
		s_grantsUnsorted = FALSE;
	}
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RANKS_BACK_OLD");
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
		std::stable_partition(s_pendingGrants.begin(), s_pendingGrants.end(), [](const PendingGrant &g) { return g.newLevel >= g.oldLevel; });
	for (size_t i = 0; i < s_pendingGrants.size(); ++i)		// (one granted may ask for another)
	{
		const PendingGrant grant = s_pendingGrants[i];
		Object *obj = TheGameLogic->findObjectByID(grant.id);
		if (obj == nullptr || obj->isDestroyed())
			continue;
		if (obj->isEffectivelyDead() && !(risesByRanks() && RA3WeaponStatuses::isOn(obj, "PHANTOM_STRUCTURE")))
			continue;
		applyLevelGrant(obj, grant.oldLevel + 1, grant.newLevel + 1, grant.feedback, TRUE);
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
	// CC3 1.9 ExperienceTrackerBase::ExperienceTrackerBase (0x5DE3CF, E1 + E2): m_currentExperience (+12) starts at 0.0f.
	// Red Alert 3 1.12 (0x7437E0, E1): initializes to getRankOneStartExperience().
	if (floatXPOn() && !Sage::cc3Sage2())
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
/// (7437E0, 4F18E0, E1) the points the lowest rank asks for
Int RA3ExperienceTracker::getRankOneStartExperience() const
{
	const RA3ExperienceLevelTemplate *lowest = m_parent != nullptr && TheRA3ExperienceLevelStore != nullptr
		? TheRA3ExperienceLevelStore->findNextLevel(m_parent->getTemplate(), 0, RA3ExperienceLevelStore::isCurrentGameSinglePlayer()) : nullptr;
	return lowest != nullptr ? lowest->getRequiredExperience() : 0;
}

//-------------------------------------------------------------------------------------------------
/// the level of a rank in this kind of game (4F18E0: some are for single player only, some for the others)
const RA3ExperienceLevelTemplate *RA3ExperienceTracker::levelOfRank(Int rank) const
{
	if (m_parent == nullptr || m_parent->getTemplate() == nullptr || TheRA3ExperienceLevelStore == nullptr)
		return nullptr;
	return TheRA3ExperienceLevelStore->findLevelByRank(m_parent->getTemplate(), rank, RA3ExperienceLevelStore::isCurrentGameSinglePlayer());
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
/// what the rank asks for; one there is none of is never reached
Int RA3ExperienceTracker::getRequiredExperienceForLevel(Int levelIndex) const
{
	if (levelIndex <= 0)
		return 0;
	const RA3ExperienceLevelTemplate *level = levelOfRank(levelIndex + 1);
	return level != nullptr ? level->getRequiredExperience() : 0x7FFFFFFF;
}

//-------------------------------------------------------------------------------------------------
/// (7438D0, 714D90, E1) what its death is worth at that rank
Int RA3ExperienceTracker::getAwardValueForLevel(Int levelIndex) const
{
	const RA3ExperienceLevelTemplate *level = levelIndex >= 0 ? levelOfRank(levelIndex + 1) : nullptr;
	return level != nullptr ? level->getExperienceAward() : 0;
}

//-------------------------------------------------------------------------------------------------
/// (6DCD20's walk, E1) the highest rank these points reach, one after the other; as a number from 0
Int RA3ExperienceTracker::computeHighestLevelForXP(Int xp) const
{
	if (m_parent == nullptr || m_parent->getTemplate() == nullptr || TheRA3ExperienceLevelStore == nullptr)
		return 0;
	const Int cap = computeVetLevelCap();
	const Bool singlePlayer = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
	Int rank = 1;
	while (const RA3ExperienceLevelTemplate *next = TheRA3ExperienceLevelStore->findNextLevel(m_parent->getTemplate(), rank, singlePlayer))
	{
		if (xp < next->getRequiredExperience() || (cap >= 0 && next->getRank() - 1 > cap))
			break;
		rank = next->getRank();
	}
	return cap < 0 && rank - 1 > (Int)LEVEL_LAST ? (Int)LEVEL_LAST : rank - 1;		// (cap < 0: GGC_RA3_VET_MISSING_RANK_OLD=1)
}

//-------------------------------------------------------------------------------------------------
/// (714D90, 6DCC90, E1) nothing for a friend; else the award of the last rank granted, none before the first. (The share of a kill is the
/// caller's: gainExperience)
Int RA3ExperienceTracker::getExperienceValue(const Object *killer) const
{
	if (killer == nullptr || m_parent == nullptr || killer->getRelationship(m_parent) == ALLIES)
		return 0;
	const Int granted = grantDeferOn() ? m_awardLevel : m_currentRank - 1;
	return granted < 0 ? 0 : getAwardValueForLevel(granted);
}

//-------------------------------------------------------------------------------------------------
/// (75C200, 4F7680, 743920, E1) at least that rank: the points each rank up to it lacks, not scaled, and each is granted.
/// GGC_RA3_LEVEL_SET_OLD=1: the rank is just set, one that is not trainable too
void RA3ExperienceTracker::setMinVeterancyLevel(VeterancyLevel newLevel, Bool provideFeedback)
{
	if (!RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_LEVEL_SET_OLD")))
	{
		setMinVeterancyLevelOld(newLevel, provideFeedback);
		return;
	}
	if (risesByRanks() && floatXPOn())
	{
		gainRanks((Int)newLevel + 1 - m_currentRank, FALSE, provideFeedback);
		return;
	}
	const Int cap = computeVetLevelCap();
	const Int level = cap >= 0 && (Int)newLevel > cap ? cap : (Int)newLevel;
	if (m_currentRank > level || !isTrainable())
		return;
	m_currentExperience = getRequiredExperienceForLevel(level);
	m_currentExperienceFloat = (Real)m_currentExperience;
	rise(provideFeedback);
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
/// (75C200, 4F7680, E1) the points it lacks for so many ranks more, as many as there are. FALSE: it has the highest
/// (75C200, 4F7680, E1) so many times the points it lacks for its next rank, until there is none. They go where all its points go: to its
/// sink, if it has one, and then its own rank stays. FALSE: there was no next rank
Bool RA3ExperienceTracker::gainRanks(Int ranks, Bool canScaleForBonus, Bool provideFeedback)
{
	Bool any = FALSE;
	for (; ranks > 0 && canGainExpForLevel(1); --ranks)
	{
		const Int lacks = getRequiredExperienceForLevel(m_currentRank) - m_currentExperience;
		if (lacks <= 0)
			break;
		addExperienceFloat((Real)lacks, canScaleForBonus, provideFeedback);
		any = TRUE;
	}
	return any;
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_RANK_STEPS_OLD=1 (and Command & Conquer 3): all of it at once
Bool RA3ExperienceTracker::gainExpForLevel(Int levelsToGain, Bool canScaleForBonus)
{
	if (risesByRanks() && floatXPOn())
		return gainRanks(levelsToGain, canScaleForBonus, TRUE);
	if (!canGainExpForLevel(levelsToGain))
		return FALSE;
	const Int cap = computeVetLevelCap();
	Int level = min(m_currentRank - 1 + levelsToGain, (Int)LEVEL_LAST);
	if (cap >= 0)
		level = min(level, cap);
	addExperiencePoints(getRequiredExperienceForLevel(level) - m_currentExperience, canScaleForBonus);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// is there a rank above that many could take it to
Bool RA3ExperienceTracker::canGainExpForLevel(Int levelsToGain) const
{
	const Int cap = computeVetLevelCap();
	Int highest = (Int)LEVEL_LAST;
	if (cap >= 0 && cap < highest)
		highest = cap;
	return levelsToGain > 0 && m_currentRank - 1 < highest;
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
//-------------------------------------------------------------------------------------------------
/// (743920, 743A10) who gets what this one earns: along the sinks as long as the next one is there. Each on the way takes its scalar of
/// the gain. A sink that keeps no experience: nobody
RA3ExperienceTracker *RA3ExperienceTracker::receiver(Real *gain)
{
	RA3ExperienceTracker *who = this;
	while (who->m_experienceSink != INVALID_ID)
	{
		const Object *sink = TheGameLogic->findObjectByID(who->m_experienceSink);
		if (sink == nullptr)
			break;
		if (gain != nullptr)
			*gain *= who->m_experienceScalar;
		who = RA3ObjectExtension::experienceTracker(sink);
		if (who == nullptr)
			return nullptr;
	}
	return who;
}

//-------------------------------------------------------------------------------------------------
/// (6DCD20, 75C270, E1) up one rank after the other while the whole points reach the next one's; each is granted by itself, so each has
/// its effect and what it gives. Never down
void RA3ExperienceTracker::rise(Bool provideFeedback)
{
	if (m_parent == nullptr || TheRA3ExperienceLevelStore == nullptr)
		return;
	const Int cap = computeVetLevelCap();
	const Bool singlePlayer = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
	while (const RA3ExperienceLevelTemplate *next = TheRA3ExperienceLevelStore->findNextLevel(m_parent->getTemplate(), m_currentRank, singlePlayer))
	{
		const Int level = next->getRank() - 1;
		if (m_currentExperience < next->getRequiredExperience() || (cap >= 0 && level > cap))
			break;
		const VeterancyLevel before = m_currentLevel;
		m_currentRank = next->getRank();
		m_currentLevel = clampToEngineLevel(level);
		m_parent->onVeterancyLevelChanged(before, m_currentLevel, provideFeedback);
	}
}

//-------------------------------------------------------------------------------------------------
/// (743920, 591520, E1) a script's UNIT_SET_MAX_LEVEL: one that has the rank gains no more. The points of one gain may still take it past.
/// GGC_RA3_MAX_LEVEL_OLD=1: the script does nothing
Bool RA3ExperienceTracker::isAtMaxRank() const
{
	return m_maxRank > 0 && m_currentRank >= m_maxRank && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_MAX_LEVEL_OLD"));
}

//-------------------------------------------------------------------------------------------------
/// (743920, E1) points for whoever receives them, by his own scalar too unless told not to, if he is trainable and not at the rank a
/// script lets him have
void RA3ExperienceTracker::addExperienceFloat(Real experienceGain, Bool canScaleForBonus, Bool provideFeedback)
{
	if (!risesByRanks())
	{
		addExperienceFloatOld(experienceGain, canScaleForBonus);
		return;
	}
	Real gain = experienceGain;
	RA3ExperienceTracker *who = receiver(&gain);
	if (who == nullptr || !who->isTrainable() || who->isAtMaxRank())
		return;
	who->m_currentExperienceFloat += canScaleForBonus ? gain * who->m_experienceScalar : gain;
	who->m_currentExperience = (Int)who->m_currentExperienceFloat;
	who->rise(provideFeedback || who != this);		// (handed on: always shown)
}

//-------------------------------------------------------------------------------------------------
/// the points, and the rank that goes with them: up as 743A10 (setExperienceAndRaiseLevel); down too, at once, for a new pilot who
/// knows nothing (7AEDB0's use) and for what takes over another's points
void RA3ExperienceTracker::setExperienceAndLevel(Int experienceIn, Bool provideFeedback)
{
	if (!risesByRanks())
	{
		setExperienceAndLevelOld(experienceIn, provideFeedback);
		return;
	}
	RA3ExperienceTracker *who = receiver(nullptr);
	if (who == nullptr || !who->isTrainable())
		return;
	who->m_currentExperience = experienceIn;
	who->m_currentExperienceFloat = (Real)experienceIn;
	const Int level = who->computeHighestLevelForXP(experienceIn);
	if (level + 1 < who->m_currentRank)
	{
		const VeterancyLevel before = who->m_currentLevel;
		who->m_currentRank = level + 1;
		who->m_currentLevel = clampToEngineLevel(level);
		if (who->m_parent != nullptr)
			who->m_parent->onVeterancyLevelChanged(before, who->m_currentLevel, provideFeedback);
		return;
	}
	who->rise(provideFeedback);
}

//-------------------------------------------------------------------------------------------------
/// (743A10, E1) a script's: the points of whoever receives them become these; up the ranks they reach, never down
void RA3ExperienceTracker::setExperienceAndRaiseLevel(Int experience, Bool provideFeedback)
{
	if (!risesByRanks())
	{
		setExperienceAndRaiseLevelOld(experience);
		return;
	}
	RA3ExperienceTracker *who = receiver(nullptr);
	if (who == nullptr || !who->isTrainable())
		return;
	who->m_currentExperience = experience;
	who->m_currentExperienceFloat = (Real)experience;
	who->rise(provideFeedback);		// (0x5914E0 passes 1; 0x57D110 -> 0x4D5260 passes 0)
}

//-------------------------------------------------------------------------------------------------
/// (0x5924E0 -> 0x7437E0, E1) UNIT_GAIN_LEVEL advances this tracker directly to the next ExperienceLevelTemplate
/// without routing through m_experienceSink or checking m_isTrainable / m_maxRank.
void RA3ExperienceTracker::gainOneRankDirect(Bool provideFeedback)
{
	if (m_parent == nullptr || m_parent->getTemplate() == nullptr || TheRA3ExperienceLevelStore == nullptr)
		return;
	const Bool singlePlayer = RA3ExperienceLevelStore::isCurrentGameSinglePlayer();
	const RA3ExperienceLevelTemplate *next = TheRA3ExperienceLevelStore->findNextLevel(m_parent->getTemplate(), m_currentRank, singlePlayer);
	if (next == nullptr)
		return;
	const Int cap = computeVetLevelCap();
	const Int level = next->getRank() - 1;
	if (cap >= 0 && level > cap)
		return;
	const VeterancyLevel before = m_currentLevel;
	m_currentRank = next->getRank();
	m_currentLevel = clampToEngineLevel(level);
	m_currentExperience = next->getRequiredExperience();
	m_currentExperienceFloat = (Real)m_currentExperience;
	m_parent->onVeterancyLevelChanged(before, m_currentLevel, provideFeedback);
}

//-------------------------------------------------------------------------------------------------
/// (77DD90 and 777350 alike) its scalar 1, its experience its own again (no sink), the points of the first rank. GGC_RA3_RUBBLE_SINK_OLD=1:
/// the sink stays
void RA3ExperienceTracker::forgetAll()
{
	if (RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RUBBLE_SINK_OLD")))
		m_experienceSink = INVALID_ID;
	m_experienceScalar = 1.0f;
	m_currentRank = 1;
	m_currentLevel = LEVEL_REGULAR;
	m_currentExperienceFloat = floatXPOn() ? (Real)getRankOneStartExperience() : 0.0f;
	m_currentExperience = (Int)m_currentExperienceFloat;
}

//-------------------------------------------------------------------------------------------------
/** (77DD90 -> 7437E0 with 1, E2; its one caller is 77E269: a building in ruins) it has learned nothing, and the first rank is given it anew.
	* What the higher ranks gave is not taken back: only 777350 puts them on that list (4E2A50). (Not to be seen: the
	* frame's list passes over the dead, 4DE030, and no building of the data has a rank above the first.) GGC_RA3_RUBBLE_RANKS_OLD=1: they are taken back */
void RA3ExperienceTracker::resetToRankOne()
{
	const VeterancyLevel before = m_currentLevel;
	const Bool hadRisen = m_currentRank != 1;
	forgetAll();
	if (grantDeferOn() && Sage::isRedAlert3Family() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_RUBBLE_RANKS_OLD")))
	{
		if (levelOfRank(1) != nullptr)
			queueGrant(m_parent, static_cast<VeterancyLevel>(LEVEL_REGULAR - 1), LEVEL_REGULAR, TRUE);
	}
	else if (hadRisen && m_parent != nullptr)
		m_parent->onVeterancyLevelChanged(before, m_currentLevel, TRUE);
}

//-------------------------------------------------------------------------------------------------
/// (777350, 7437E0 with 1, E1) as above, and the first rank is given anew, from none, with all that shows a promotion. The frame's list gives
/// first and takes back then (4DE030), so what the higher ranks brought goes with it. One that has no ranks: nothing
void RA3ExperienceTracker::startOver()
{
	if (levelOfRank(m_currentRank) == nullptr)
		return;
	const VeterancyLevel before = m_currentLevel;
	const Bool hadRisen = m_currentRank != 1;
	m_experienceSink = INVALID_ID;
	forgetAll();
	if (hadRisen && m_parent != nullptr)		// (4E2A50: what they gave goes)
		m_parent->onVeterancyLevelChanged(before, m_currentLevel, TRUE);
	if (grantDeferOn())
		queueGrant(m_parent, static_cast<VeterancyLevel>(LEVEL_REGULAR - 1), LEVEL_REGULAR, TRUE);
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
	XferVersion currentVersion = 2;		// 2: the rank a script allows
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
	if (version >= 2)
		xfer->xferInt(&m_maxRank);
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceTracker::loadPostProcess()
{
}
