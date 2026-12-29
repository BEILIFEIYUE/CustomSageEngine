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
// RA3ExperienceTracker.h -- Standalone 1:1 Red Alert 3 / Uprising
// ExperienceTracker & DelayedExperienceLevelGrantSystem (retail 0x007437E0 /
// 0x006DCD20 / 0x00743920 / 0x004DB240 / 0x004DE030), completely decoupled
// from Zero Hour ExperienceTracker.h.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameCommon.h"
#include "Common/GameMemory.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"

class Object;
class RA3ExperienceLevelTemplate;

class RA3ExperienceTracker : public MemoryPoolObject, public Snapshot
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ExperienceTracker, "RA3ExperienceTrackerPool")
public:
	explicit RA3ExperienceTracker(Object *parent);

	VeterancyLevel getVeterancyLevel() const { return m_currentLevel; }
	Int getCurrentRank() const { return m_currentRank; }
	Int getExperienceValue(const Object *killer) const;
	Int getCurrentExperience() const { return m_currentExperience; }
	Real getCurrentExperienceFloat() const { return m_currentExperienceFloat; }

	Bool isTrainable() const { return m_isTrainable; }
	void setTrainable(Bool trainable) { m_isTrainable = trainable; }
	void resetTrainable();
	Bool isAcceptingExperiencePoints() const { return m_isTrainable || (m_experienceSink != INVALID_ID); }

	void setVeterancyLevel(VeterancyLevel newLevel, Bool provideFeedback = TRUE);
	void setMinVeterancyLevel(VeterancyLevel newLevel, Bool provideFeedback = TRUE);
	void addExperiencePoints(Int experienceGain, Bool canScaleForBonus = TRUE);
	void addExperienceFloat(Real experienceGain, Bool canScaleForBonus = TRUE, Bool provideFeedback = TRUE);
	Bool gainRanks(Int ranks, Bool canScaleForBonus, Bool provideFeedback);		///< (75C200)
	Bool gainExpForLevel(Int levelsToGain, Bool canScaleForBonus = TRUE);
	Bool canGainExpForLevel(Int levelsToGain) const;
	void setExperienceAndLevel(Int experienceIn, Bool provideFeedback = TRUE);
	void setExperienceAndRaiseLevel(Int experience, Bool provideFeedback = TRUE);	///< (0x743A10, 0x6DCD20) the rank stays where the points are too few for it
	void gainOneRankDirect(Bool provideFeedback);	///< (0x5924E0 -> 0x7437E0) UNIT_GAIN_LEVEL direct rank advance

	void setExperienceSink(ObjectID sink) { m_experienceSink = sink; }
	ObjectID getExperienceSink() const { return m_experienceSink; }

	void setMaxRank(Int rank) { m_maxRank = rank; }		///< (591520) a script's; 0: none

	Real getExperienceScalar() const { return m_experienceScalar; }
	void setExperienceScalar(Real scalar) { m_experienceScalar = scalar; }

	/// Retail 0x0077DD90 -> 0x007437E0: structure rubble transition resets to Rank 1
	void resetToRankOne();
	void forgetAll();		///< its fields as those of one that is new
	void startOver();		///< 777350: somebody new drives it
	/// Retail Uprising 0x007F8A10 / 0x0075A100: transfer experience & scalar on ReplaceSelf
	void transferExperienceFrom(const RA3ExperienceTracker *src, Bool provideFeedback = TRUE);

	static Bool floatXPOn();
	static Bool grantDeferOn();
	static void queueGrant(const Object *obj, VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback);
	static void applyLevelGrant(Object *obj, Int oldRank, Int newRank, Bool provideFeedback, Bool isDeferredFlush);
	static void flushGrants();
	static void resetGrants();
	static void xferRA3State(Xfer *xfer, Object *obj);

	// Snapshot interface
	virtual void crc(Xfer *xfer) override;
	virtual void xfer(Xfer *xfer) override;
	virtual void loadPostProcess() override;

private:
	RA3ExperienceTracker *receiver(Real *gain);		///< (743920) along the sinks
	Bool isAtMaxRank() const;
	void rise(Bool provideFeedback);		///< (6DCD20) rank by rank
	void addExperienceFloatOld(Real experienceGain, Bool canScaleForBonus);
	void setExperienceAndLevelOld(Int experienceIn, Bool provideFeedback);
	void setExperienceAndRaiseLevelOld(Int experience);
	void setMinVeterancyLevelOld(VeterancyLevel newLevel, Bool provideFeedback);
	const RA3ExperienceLevelTemplate *levelOfRank(Int rank) const;
	Int computeVetLevelCap() const;
	Int getRequiredExperienceForLevel(Int levelIndex) const;
	Int getAwardValueForLevel(Int levelIndex) const;
	Int getRankOneStartExperience() const;
	Int computeHighestLevelForXP(Int xp) const;

	Object *m_parent;
	VeterancyLevel m_currentLevel;
	Int m_currentRank;
	Int m_currentExperience;
	Real m_currentExperienceFloat;
	Int m_awardLevel;
	ObjectID m_experienceSink;
	Real m_experienceScalar;
	Bool m_isTrainable;
	Int m_maxRank = 0;		///< (+40)
};
