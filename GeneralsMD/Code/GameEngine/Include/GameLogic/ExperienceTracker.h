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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ExperienceTracker.h //////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, February 2002
// Desc:   Keeps track of experience points so Veterance levels can be gained
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "Common/GameMemory.h"
#include "Common/Snapshot.h"

class Object;

class ExperienceTracker : public MemoryPoolObject, public Snapshot
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ExperienceTracker, "ExperienceTrackerPool" )
public:
	ExperienceTracker(Object *parent);

	VeterancyLevel getVeterancyLevel() const { return m_currentLevel; }			///< What level am I?
	Int getExperienceValue( const Object* killer ) const;										///< How much do give for being killed
	Int getCurrentExperience() const { return m_currentExperience; };	///< How much experience do I have at the moment?
	Bool isTrainable() const;																						///< Can I gain experience?
	void setTrainable(Bool trainable);																	///< Set whether I can gain experience
	void resetTrainable();																							///< Set to default trainable state from template
	Bool isAcceptingExperiencePoints() const;														///< Either I am trainable, or I have a Sink set up

	void setVeterancyLevel( VeterancyLevel newLevel, Bool provideFeedback = TRUE );						///< Set Level to this
	void setMinVeterancyLevel( VeterancyLevel newLevel, Bool provideFeedback = TRUE );					///< Set Level to AT LEAST this... if we are already >= this level, do nothing.
	void addExperiencePoints( Int experienceGain, Bool canScaleForBonus = TRUE );	///< Gain this many exp.
	Bool gainExpForLevel(Int levelsToGain, Bool canScaleForBonus = TRUE );			  ///< Gain enough exp to gain a level. return false if can't gain a level.
	Bool canGainExpForLevel(Int levelsToGain) const;															///< return same value as gainExpForLevel, but don't change anything
	void setExperienceAndLevel(Int experienceIn, Bool provideFeedback = TRUE );
	void setExperienceSink( ObjectID sink );											///< My experience actually goes to this person (loose couple)
	ObjectID getExperienceSink() const;

	Real getExperienceScalar() const { return m_experienceScalar; }
	void setExperienceScalar( Real scalar ) { m_experienceScalar = scalar; }

	// OpenCNC (Red Alert 3, rules 4; E151 12-05, the veterancy package 2: claude_docs/xppkg2_1205.md)
	/// (XP-4) a Red Alert 3 game under rules 4 and GGC_RA3_VET_FLOAT_XP_OLD not 1: the experience is a Real, born at its Rank 1's
	/// RequiredExperience, added unrounded, compared truncated (7437E0 / 745EF0 / 743920 / 6DCD20)
	static Bool ra3FloatXPOn();
	/// (XP-3) a Red Alert 3 game under rules 4 and GGC_RA3_VET_GRANT_DEFER_OLD not 1: what a level brings waits for the end of
	/// the objects' updates (75C270 -> 4E29E0; GameLogic_update 4F89C4 -> 4DE030)
	static Bool ra3GrantDeferOn();
	/// (XP-4) gains that much as a Real (743920: through its sinks, times each one's scalar; then its own scalar if it may)
	void ra3AddExperience( Real experienceGain, Bool canScaleForBonus = TRUE );
	/// (XP-3) queues what a level change brings: {object, old level, new level, feedback}
	static void ra3QueueGrant( const Object *obj, VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback );
	/// (XP-3) GameLogic::update, after the players' update: grants the queue in order, then empties it (4DE030)
	static void ra3FlushGrants();
	/// (XP-3) GameLogic::reset: an empty queue
	static void ra3ResetGrants();
	/// (XP-3 / XP-4) the tracker's Red Alert 3 part, saved with the object's RA3WeaponStatuses: its Real experience, the level
	/// whose award it is worth, its grants still queued
	static void ra3XferRA3( Xfer *xfer, Object *obj );
	/// (R44A-22) a building turned to rubble: its experience 0, its scalar 1.0, level 0, then Rank 1 again (77DD90 -> 7437E0)
	void ra3ResetToRankOne();
	/// OpenCNC (Uprising RU1-14, 0x007F8A10 / 0x0075A100): transfer experience scalar, float XP, and veterancy level on ReplaceSelf
	void ra3TransferExperienceFrom( const ExperienceTracker *src, Bool provideFeedback = TRUE );

	// --------------- inherited from Snapshot interface --------------
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	Object*						m_parent;														///< Object I am owned by
	VeterancyLevel		m_currentLevel;											///< Level of experience
	Int								m_currentExperience;								///< Number of experience points
	ObjectID					m_experienceSink;										///< ID of object I have pledged my experience point gains to
	Real							m_experienceScalar;									///< Scales any experience gained by this multiplier.
	Bool							m_isTrainable;											///< Can I gain experience?
	Real							m_ra3XP;											///< (rules 4, XP-4) the experience as a Real (ra3FloatXPOn); m_currentExperience its truncation
	Int								m_ra3AwardLevel;									///< (rules 4, XP-3) the level whose ExperienceAward it is worth (7438D0, at its grant); -1: none yet
};
