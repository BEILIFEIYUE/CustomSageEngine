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

// FILE: ExperienceTracker.cpp //////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, February 2002
// Desc:   Keeps track of experience points so Veterance levels can be gained
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Xfer.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, XP-1: Pathfinder::ra3Rules4Game)
#include "Common/GameState.h"	// (rules 4, E151 XP-3: isInLoadGame)
#include "GameClient/Eva.h"	// (rules 4, E151 XP-3: the announcer at the grant)
#include "GameLogic/Module/RA3AttributeModifierPool.h"	// (rules 4, E151 XP-3: the level's modifiers and upgrades at the grant)
#include <algorithm>	// (rules 4, E151 XP-3: std::stable_sort)
#include <vector>

//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, rules 4; E109 11-30, XP-1: claude_docs/exp_audit_1130 (continued) 4-1, vetpkg1_1130.md; IDA: 6DCD20,
/// the level check: the next level by 4F18E0, none -> it stops; 7437E0: born at Rank 1; E1; the data, E2): the highest
/// level the object may have: its ExperienceLevelTemplates from Rank 1 on, less one (ThingTemplate::getRA3ExperienceLevels,
/// the importer's "RA3ExperienceLevels"). An object with Rank 1 alone (the base defences, superweapons, yards, ...) stays
/// at Rank 1 for ever and is worth its Rank 1 ExperienceAward when killed; its experience still adds up. Before: its
/// missing levels' ExperienceRequired 1 made it heroic at its first point, worth 0. -1 (no limit): no such line, a full
/// table, not Red Alert 3 under rules 4, or GGC_RA3_VET_MISSING_RANK_OLD=1 (as before)
static Int ra3VetLevelCap( const Object *parent )
{
	if( parent == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return -1;
	const Int levels = parent->getTemplate()->getRA3ExperienceLevels();
	if( levels <= 0 || levels - 1 >= (Int)LEVEL_LAST )
		return -1;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_VET_MISSING_RANK_OLD" );
	if( old != nullptr && old[0] == '1' )
		return -1;
	return levels - 1;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E151 12-05, XP-4: claude_docs/xppkg2_1205.md; 7437E0 / 745EF0 / 743920 / 6DCD20, E1; t24 E3: a sentry gun's
/// 1 + 2500) the experience as a Real; GGC_RA3_VET_FLOAT_XP_OLD=1: an Int from 0, each kill rounded, as before
/*static*/ Bool ExperienceTracker::ra3FloatXPOn()
{
	if( !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_VET_FLOAT_XP_OLD" );
	return !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E151 12-05, XP-3 / XP-7: claude_docs/xppkg2_1205.md; 75C270 -> 4E29E0, 4DE030 / 4DB240 / 7438D0, E1; 4F89C4,
/// E2) the deferred level grants; GGC_RA3_VET_GRANT_DEFER_OLD=1: all at once in Object::onVeterancyLevelChanged, as before
/*static*/ Bool ExperienceTracker::ra3GrantDeferOn()
{
	if( !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_VET_GRANT_DEFER_OLD" );
	return !( old != nullptr && old[0] == '1' );
}

/// (XP-3) a queued grant (4E29E0's node {object id, level, feedback}; the old level for the announcer's "promoted", the number
/// for the order after a load)
struct RA3VetGrant
{
	UnsignedInt seq;
	ObjectID id;
	Int oldLevel;
	Int newLevel;
	Bool feedback;
};
static std::vector<RA3VetGrant> s_ra3Grants;	///< (XP-3) the queue (DelayedExperienceLevelGrantSystem's "give" list)
static UnsignedInt s_ra3GrantSeq = 0;	///< (XP-3) the next grant's number
static Bool s_ra3GrantsUnsorted = FALSE;	///< (XP-3) loaded grants not in their order yet

//-------------------------------------------------------------------------------------------------
/*static*/ void ExperienceTracker::ra3QueueGrant( const Object *obj, VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback )
{
	if( obj == nullptr )
		return;
	RA3VetGrant g;
	g.seq = s_ra3GrantSeq++;
	g.id = obj->getID();
	g.oldLevel = (Int)oldLevel;
	g.newLevel = (Int)newLevel;
	g.feedback = provideFeedback;
	s_ra3Grants.push_back( g );
}

//-------------------------------------------------------------------------------------------------
/** (XP-3) 4DE030: each grant in its order, for an object still there and alive (+0x471 bit 0 clear; one with status 91
	PHANTOM_STRUCTURE too: none here, STAND-IN), 4DB240: the level's attribute modifiers (for good) and upgrades (the pool's
	onVeterancyLevelChanged: those of the levels at or below it), with feedback from logic frame 10 on the announcer
	(4DB0B0's; its LevelUpFxList / LevelUpOCL, and the LEVELED model condition for 3 s, are the drawing's: not here, XP-8), what it
	is worth when killed (7438D0: the award of the level granted). The level's ModelConditionState (SPECIAL_CHEERING, XP-7) has no
	reader in the data: not set (XP-8). A grant queued meanwhile is granted in this flush too (4DE030 walks its list to the end) */
/*static*/ void ExperienceTracker::ra3FlushGrants()
{
	if( s_ra3Grants.empty() )
		return;
	if( s_ra3GrantsUnsorted )
	{
		std::stable_sort( s_ra3Grants.begin(), s_ra3Grants.end(),
		                  []( const RA3VetGrant &a, const RA3VetGrant &b ) { return a.seq < b.seq; } );
		s_ra3GrantsUnsorted = FALSE;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	for( size_t i = 0; i < s_ra3Grants.size(); ++i )
	{
		const RA3VetGrant g = s_ra3Grants[i];
		Object *obj = TheGameLogic->findObjectByID( g.id );
		if( obj == nullptr || obj->isEffectivelyDead() || obj->isDestroyed() )
			continue;
		if( RA3AttributeModifierPool *pool = obj->getRA3AttributeModifierPool() )
			pool->onVeterancyLevelChanged( g.newLevel );
		if( g.feedback && now >= 10 && g.newLevel > g.oldLevel && TheEva )
			TheEva->playRA3Of( obj->getTemplate(), "promotedOwner", obj->getControllingPlayer() );
		if( ExperienceTracker *t = obj->getExperienceTracker() )
			t->m_ra3AwardLevel = g.newLevel;
	}
	s_ra3Grants.clear();
}

//-------------------------------------------------------------------------------------------------
/*static*/ void ExperienceTracker::ra3ResetGrants()
{
	s_ra3Grants.clear();
	s_ra3GrantSeq = 0;
	s_ra3GrantsUnsorted = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (XP-3 / XP-4) RA3WeaponStatuses::xfer's part for the tracker (from the version this package gave it on: the Generals
	tracker's own xfer stays as it was): the Real experience, the award level, the object's grants still queued (an experience gained after the flush, by a
	delayed hit or a test's command, waits for the next frame's). Loading puts them back in the queue, in their order */
/*static*/ void ExperienceTracker::ra3XferRA3( Xfer *xfer, Object *obj )
{
	ExperienceTracker *t = obj ? obj->getExperienceTracker() : nullptr;
	Real xp = t ? ( ra3FloatXPOn() ? t->m_ra3XP : (Real)t->m_currentExperience ) : 0.0f;
	Int award = t ? t->m_ra3AwardLevel : -1;
	xfer->xferReal( &xp );
	xfer->xferInt( &award );
	std::vector<RA3VetGrant> mine;
	if( xfer->getXferMode() != XFER_LOAD && obj )
		for( const RA3VetGrant &g : s_ra3Grants )
			if( g.id == obj->getID() )
				mine.push_back( g );
	UnsignedShort count = (UnsignedShort)mine.size();
	xfer->xferUnsignedShort( &count );
	if( xfer->getXferMode() == XFER_LOAD )
		mine.assign( count, RA3VetGrant() );
	for( RA3VetGrant &g : mine )
	{
		xfer->xferUnsignedInt( &g.seq );
		xfer->xferInt( &g.oldLevel );
		xfer->xferInt( &g.newLevel );
		xfer->xferBool( &g.feedback );
	}
	if( xfer->getXferMode() == XFER_LOAD )
	{
		if( t )
		{
			t->m_ra3XP = xp;
			t->m_ra3AwardLevel = award;
		}
		for( RA3VetGrant &g : mine )
		{
			g.id = obj ? obj->getID() : INVALID_ID;
			s_ra3Grants.push_back( g );
			s_ra3GrantsUnsorted = TRUE;
			if( g.seq >= s_ra3GrantSeq )
				s_ra3GrantSeq = g.seq + 1;
		}
	}
}



//-------------------------------------------------------------------------------------------------
ExperienceTracker::ExperienceTracker(Object *parent) :
	m_parent(parent),
	m_currentLevel(LEVEL_REGULAR),
	m_experienceSink(INVALID_ID),
	m_experienceScalar( 1.0f ),
	m_currentExperience(0)
{
	resetTrainable();
	// OpenCNC (rules 4, E151 12-05) XP-4: born with its Rank 1's RequiredExperience (7437E0); XP-3: what Rank 1 is worth from the
	// first grant on (the birth's, without feedback; none queued for an object being loaded: its saved part comes back)
	m_ra3XP = 0.0f;
	m_ra3AwardLevel = -1;
	if( ra3FloatXPOn() )
	{
		m_ra3XP = (Real)parent->getTemplate()->getRA3StartExperience();
		m_currentExperience = (Int)m_ra3XP;
	}
	if( ra3GrantDeferOn() && !( TheGameState && TheGameState->isInLoadGame() ) )
		ra3QueueGrant( parent, LEVEL_REGULAR, LEVEL_REGULAR, FALSE );
}

//-------------------------------------------------------------------------------------------------
ExperienceTracker::~ExperienceTracker()
{
}

//-------------------------------------------------------------------------------------------------
Int ExperienceTracker::getExperienceValue( const Object* killer ) const
{
	// No experience for killing an ally, cheater.
	if( killer->getRelationship( m_parent ) == ALLIES )
		return 0;

	// OpenCNC (rules 4, E151 12-05, XP-3; 714D90 / 6DCC90 read 7438D0's, E1) the award of the level granted last (none before its first
	// grant: 0); a level gained this frame is worth its award after the flush. GGC_RA3_VET_GRANT_DEFER_OLD=1: its level's now
	if( ra3GrantDeferOn() )
		return m_ra3AwardLevel < 0 ? 0 : m_parent->getTemplate()->getExperienceValue( (VeterancyLevel)m_ra3AwardLevel );

	return m_parent->getTemplate()->getExperienceValue(m_currentLevel);
}

//-------------------------------------------------------------------------------------------------
Bool ExperienceTracker::isTrainable() const
{
	return m_isTrainable;
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::setTrainable(Bool trainable)
{
	m_isTrainable = trainable;
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::resetTrainable()
{
	m_isTrainable = m_parent->getTemplate()->isTrainable();
}

//-------------------------------------------------------------------------------------------------
Bool ExperienceTracker::isAcceptingExperiencePoints() const
{
	return isTrainable() || (m_experienceSink != INVALID_ID);
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::setExperienceSink( ObjectID sink )
{
	m_experienceSink = sink;
}

//-------------------------------------------------------------------------------------------------
ObjectID ExperienceTracker::getExperienceSink() const
{
	return m_experienceSink;
}

//-------------------------------------------------------------------------------------------------
// Set Level to AT LEAST this... if we are already >= this level, do nothing.
void ExperienceTracker::setMinVeterancyLevel( VeterancyLevel newLevel, Bool provideFeedback )
{
	// This does not check for IsTrainable, because this function is for explicit setting,
	// so the setter is assumed to know what they are doing.  The game function
	// of addExperiencePoints cares about Trainability.
	// (rules 4, XP-1) no level past its last Rank (ra3VetLevelCap; GGC_RA3_VET_MISSING_RANK_OLD)
	const Int ra3Cap = ra3VetLevelCap( m_parent );
	if( ra3Cap >= 0 && (Int)newLevel > ra3Cap )
		newLevel = (VeterancyLevel)ra3Cap;
	if (m_currentLevel < newLevel)
	{
		VeterancyLevel oldLevel = m_currentLevel;
		m_currentLevel = newLevel;
		m_currentExperience = m_parent->getTemplate()->getExperienceRequired(m_currentLevel); //Minimum for this level
		if( ra3FloatXPOn() )
			m_ra3XP = (Real)m_currentExperience;	// (rules 4, E151 XP-4)
		if (m_parent)
			m_parent->onVeterancyLevelChanged( oldLevel, newLevel, provideFeedback );
	}
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::setVeterancyLevel( VeterancyLevel newLevel, Bool provideFeedback )
{
	// This does not check for IsTrainable, because this function is for explicit setting,
	// so the setter is assumed to know what they are doing.  The game function
	// of addExperiencePoints cares about Trainability, if flagged thus.
	// (rules 4, XP-1) no level past its last Rank (ra3VetLevelCap; GGC_RA3_VET_MISSING_RANK_OLD)
	const Int ra3Cap = ra3VetLevelCap( m_parent );
	if( ra3Cap >= 0 && (Int)newLevel > ra3Cap )
		newLevel = (VeterancyLevel)ra3Cap;
	if (m_currentLevel != newLevel)
	{
		VeterancyLevel oldLevel = m_currentLevel;
		m_currentLevel = newLevel;
		m_currentExperience = m_parent->getTemplate()->getExperienceRequired(m_currentLevel); //Minimum for this level
		if( ra3FloatXPOn() )
			m_ra3XP = (Real)m_currentExperience;	// (rules 4, E151 XP-4)
		if (m_parent)
			m_parent->onVeterancyLevelChanged( oldLevel, newLevel, provideFeedback );
	}
}

//-------------------------------------------------------------------------------------------------
Bool ExperienceTracker::gainExpForLevel(Int levelsToGain, Bool canScaleForBonus)
{
	Int newLevel = (Int)m_currentLevel + levelsToGain;
	if (newLevel > LEVEL_LAST)
		newLevel = LEVEL_LAST;
	// (rules 4, XP-1) no level past its last Rank (ra3VetLevelCap; GGC_RA3_VET_MISSING_RANK_OLD)
	const Int ra3Cap = ra3VetLevelCap( m_parent );
	if( ra3Cap >= 0 && newLevel > ra3Cap )
		newLevel = ra3Cap;
	// gain what levels we can, even if we can't use 'em all
	if (newLevel > m_currentLevel)
	{
		Int experienceNeeded = m_parent->getTemplate()->getExperienceRequired(newLevel) - m_currentExperience;
		addExperiencePoints( experienceNeeded, canScaleForBonus );
		return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Bool ExperienceTracker::canGainExpForLevel(Int levelsToGain) const
{
	Int newLevel = (Int)m_currentLevel + levelsToGain;
	// return true if we can gain levels, even if we can't gain ALL the levels requested
	if (newLevel > LEVEL_LAST)
		newLevel = LEVEL_LAST;
	// (rules 4, XP-1) no level past its last Rank (ra3VetLevelCap; GGC_RA3_VET_MISSING_RANK_OLD)
	const Int ra3Cap = ra3VetLevelCap( m_parent );
	if( ra3Cap >= 0 && newLevel > ra3Cap )
		newLevel = ra3Cap;
	return (newLevel > m_currentLevel);
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::addExperiencePoints( Int experienceGain, Bool canScaleForBonus)
{
	// OpenCNC (rules 4, E151 12-05, XP-4) as a Real (ra3AddExperience); GGC_RA3_VET_FLOAT_XP_OLD=1: as before
	if( ra3FloatXPOn() )
	{
		ra3AddExperience( (Real)experienceGain, canScaleForBonus );
		return;
	}

	if( m_experienceSink != INVALID_ID )
	{
		// I have been set up to give my experience to someone else
		Object *sinkPointer = TheGameLogic->findObjectByID( m_experienceSink );
		if( sinkPointer )
		{
			// Not a fatal failure if not valid, he died when I was in the air.
			sinkPointer->getExperienceTracker()->addExperiencePoints( experienceGain * m_experienceScalar, canScaleForBonus );
			return;
		}
	}

	if( !isTrainable() )
		return; //safety

	VeterancyLevel oldLevel = m_currentLevel;

	Int amountToGain = experienceGain;
	if ( canScaleForBonus )
		amountToGain *= m_experienceScalar;


	m_currentExperience += amountToGain;

	Int levelIndex = 0;
	while( ( (levelIndex + 1) < LEVEL_COUNT) &&
		m_currentExperience >= m_parent->getTemplate()->getExperienceRequired(levelIndex + 1)
		)
	{
		// If there is a higher level to qualify for, and I qualify for it, advance the index
		levelIndex++;
	}

	// (rules 4, XP-1) no level past its last Rank: an object with Rank 1 alone stays at Rank 1 (ra3VetLevelCap;
	// GGC_RA3_VET_MISSING_RANK_OLD)
	const Int ra3Cap = ra3VetLevelCap( m_parent );
	if( ra3Cap >= 0 && levelIndex > ra3Cap )
		levelIndex = ra3Cap;
	m_currentLevel = (VeterancyLevel)levelIndex;

	if( oldLevel != m_currentLevel )
	{
		// Edge trigger special level gain effects.
		m_parent->onVeterancyLevelChanged( oldLevel, m_currentLevel );
	}

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E151 12-05, XP-4; 743920 / 6DCD20, E1) gains that much as a Real: through its sinks, times each one's scalar;
	then, if it takes experience, times its own scalar if it may; its levels as its truncated experience reaches them (only up: it
	only grows). The Rank cap (+0x28: XP-9) has no writer found: none here */
void ExperienceTracker::ra3AddExperience( Real experienceGain, Bool canScaleForBonus )
{
	if( m_experienceSink != INVALID_ID )
	{
		Object *sinkPointer = TheGameLogic->findObjectByID( m_experienceSink );
		if( sinkPointer )
		{
			sinkPointer->getExperienceTracker()->ra3AddExperience( experienceGain * m_experienceScalar, canScaleForBonus );
			return;
		}
	}

	if( !isTrainable() )
		return;

	VeterancyLevel oldLevel = m_currentLevel;
	m_ra3XP += canScaleForBonus ? experienceGain * m_experienceScalar : experienceGain;
	m_currentExperience = (Int)m_ra3XP;

	Int levelIndex = 0;
	while( ( (levelIndex + 1) < LEVEL_COUNT) &&
	       m_currentExperience >= m_parent->getTemplate()->getExperienceRequired(levelIndex + 1) )
		levelIndex++;
	const Int ra3Cap = ra3VetLevelCap( m_parent );
	if( ra3Cap >= 0 && levelIndex > ra3Cap )
		levelIndex = ra3Cap;
	m_currentLevel = (VeterancyLevel)levelIndex;

	if( oldLevel != m_currentLevel )
		m_parent->onVeterancyLevelChanged( oldLevel, m_currentLevel );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E151 12-05, R44A-22; 77DD90 -> 7437E0, E1 + E2; t24 E3: each building's 75C270(Rank 1) the frame it dies)
	a building turned to rubble (ActiveBody): its experience 0, its scalar 1.0, level 0; then its Rank 1 again: the experience of
	its Rank 1 (XP-4's start; 0 as before without it), the level's grant queued (dropped: the building is dead by the flush; at
	once without XP-3). Its sink stays. Only when the level changes does anything follow it (from level 0 nothing would) */
void ExperienceTracker::ra3ResetToRankOne()
{
	const VeterancyLevel oldLevel = m_currentLevel;
	m_experienceScalar = 1.0f;
	m_currentLevel = LEVEL_REGULAR;
	m_ra3XP = ra3FloatXPOn() ? (Real)m_parent->getTemplate()->getRA3StartExperience() : 0.0f;
	m_currentExperience = (Int)m_ra3XP;
	if( oldLevel != m_currentLevel )
		m_parent->onVeterancyLevelChanged( oldLevel, m_currentLevel, TRUE );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Uprising RU1-14, 0x007F8A10 / 0x0075A100): copies m_experienceScalar and exact experience (m_ra3XP / m_currentExperience)
	from src onto this tracker, updating m_currentLevel and triggering onVeterancyLevelChanged if promoted */
void ExperienceTracker::ra3TransferExperienceFrom( const ExperienceTracker *src, Bool provideFeedback )
{
	if( src == nullptr || !isTrainable() )
		return;
	m_experienceScalar = src->m_experienceScalar;
	const VeterancyLevel oldLevel = m_currentLevel;
	if( ra3FloatXPOn() )
	{
		m_ra3XP = src->m_ra3XP;
		m_currentExperience = (Int)m_ra3XP;
	}
	else
	{
		m_currentExperience = src->m_currentExperience;
	}
	Int levelIndex = 0;
	while( ( (levelIndex + 1) < LEVEL_COUNT ) &&
		m_currentExperience >= m_parent->getTemplate()->getExperienceRequired( levelIndex + 1 ) )
	{
		levelIndex++;
	}
	if( levelIndex < (Int)src->m_currentLevel )
		levelIndex = (Int)src->m_currentLevel;
	const Int ra3Cap = ra3VetLevelCap( m_parent );
	if( ra3Cap >= 0 && levelIndex > ra3Cap )
		levelIndex = ra3Cap;
	m_currentLevel = (VeterancyLevel)levelIndex;
	if( oldLevel != m_currentLevel && m_parent != nullptr )
		m_parent->onVeterancyLevelChanged( oldLevel, m_currentLevel, provideFeedback );
}
//-------------------------------------------------------------------------------------------------
void ExperienceTracker::setExperienceAndLevel( Int experienceIn, Bool provideFeedback )
{
	if( m_experienceSink != INVALID_ID )
	{
		// I have been set up to give my experience to someone else
		Object *sinkPointer = TheGameLogic->findObjectByID( m_experienceSink );
		if( sinkPointer )
		{
			// Not a fatal failure if not valid, he died when I was in the air.
			sinkPointer->getExperienceTracker()->setExperienceAndLevel( experienceIn, provideFeedback );
			return;
		}
	}

	if( !isTrainable() )
		return; //safety

	VeterancyLevel oldLevel = m_currentLevel;

	m_currentExperience = experienceIn;
	if( ra3FloatXPOn() )
		m_ra3XP = (Real)experienceIn;	// (rules 4, E151 XP-4)

	Int levelIndex = 0;
	while( ( (levelIndex + 1) < LEVEL_COUNT) &&
		m_currentExperience >= m_parent->getTemplate()->getExperienceRequired(levelIndex + 1)
		)
	{
		// If there is a level to qualify for, and I qualify for it, advance the index
		levelIndex++;
	}

	// (rules 4, XP-1) no level past its last Rank: an object with Rank 1 alone stays at Rank 1 (ra3VetLevelCap;
	// GGC_RA3_VET_MISSING_RANK_OLD)
	const Int ra3Cap = ra3VetLevelCap( m_parent );
	if( ra3Cap >= 0 && levelIndex > ra3Cap )
		levelIndex = ra3Cap;
	m_currentLevel = (VeterancyLevel)levelIndex;

	if( oldLevel != m_currentLevel )
	{
		// Edge trigger special level gain effects.
		m_parent->onVeterancyLevelChanged( oldLevel, m_currentLevel, provideFeedback ); //<<== paradox! this may be a level lost!
	}

}

//-----------------------------------------------------------------------------
void ExperienceTracker::crc( Xfer *xfer )
{
	xfer->xferInt( &m_currentExperience );
	xfer->xferUser( &m_currentLevel, sizeof( VeterancyLevel ) );
	if( ra3FloatXPOn() )
		xfer->xferReal( &m_ra3XP );	// (rules 4, E151 12-05, XP-4) its Real experience
#if !RETAIL_COMPATIBLE_CRC
	xfer->xferBool(&m_isTrainable);
#endif
}

//-----------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: TheSuperHackers @tweak Serialize m_isTrainable
	*/
// ----------------------------------------------------------------------------
void ExperienceTracker::xfer( Xfer *xfer )
{

	// version
#if RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 1;
#else
	XferVersion currentVersion = 2;
#endif
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// no need to save the m_parent pointer, it is connected on allocation time
	// m_parent

	// current level
	xfer->xferUser( &m_currentLevel, sizeof( VeterancyLevel ) );

	// current experience
	xfer->xferInt( &m_currentExperience );

	// experience sink
	xfer->xferObjectID( &m_experienceSink );

	// experience scalar
	xfer->xferReal( &m_experienceScalar );

	if (version >= 2)
		xfer->xferBool(&m_isTrainable);

	// OpenCNC (rules 4, E151 12-05, XP-3 / XP-4) the Red Alert 3 part as from the level and experience loaded (the object's
	// RA3WeaponStatuses brings the saved one back: ExperienceTracker::ra3XferRA3); the file's layout as before
	if( xfer->getXferMode() == XFER_LOAD )
	{
		m_ra3XP = (Real)m_currentExperience;
		m_ra3AwardLevel = (Int)m_currentLevel;
	}
}

//-----------------------------------------------------------------------------
void ExperienceTracker::loadPostProcess()
{

}

