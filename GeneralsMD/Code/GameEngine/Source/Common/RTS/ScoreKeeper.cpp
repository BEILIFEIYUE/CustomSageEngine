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

// FILE: ScoreKeeper.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Electronic Arts Pacific.
//
//                       Confidential Information
//                Copyright (C) 2002 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
//	created:	Jun 2002
//
//	Filename: 	ScoreKeeper.cpp
//
//	author:		Chris Huybregts
//
//	purpose:	Score Keeper class will be an object attached to each player
//						that will maintain accurate counts for the various stats we
//						want to show on the score screen.  The information in here
//						could also be used for the observer screen
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/KindOf.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/ScoreKeeper.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"

//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

namespace
{
// RA3 1.12 0x008538F0 (unk_CE8D84 / unk_CE8DC8, E1 + E2):
// Structure scoring mask = any of these 13 KindOf bits AND NOT UNPACKS_INTO_BUILDING (bit 158, +208 & 0x40000000).
// Unit scoring check (0x008513A0 / 0x0084DF90 / 0x00857890) = !isStructure AND SCORE (bit 40, +196 & 0x100).
struct RA3ScoreKindBits
{
	Int structureBits[13];
	Int unpacksIntoBuildingBit;
	Int scoreBit;
	Int superWeaponBit;
	Bool ready;
};

const RA3ScoreKindBits &ra3ScoreKindBits()
{
	static RA3ScoreKindBits s_bits = {};
	if (!s_bits.ready && (Sage::isRedAlert3Family() || Sage::inDualGame()))
	{
		static const char *const STRUCTURE_KINDS[13] = {
			"FS_POWER",
			"FS_FACTORY",
			"FS_BASE_DEFENSE",
			"FS_TECHNOLOGY",
			"FS_CASH_PRODUCER",
			"FS_MONEY_STORAGE",
			"FS_WAR_FACTORY",
			"FS_BARRACKS",
			"FS_RADAR",
			"FS_AIR_FIELD",
			"FS_TECH_CENTER",
			"SUPER_WEAPON",
			"OUTPOST",
		};
		for (int i = 0; i < 13; ++i)
			s_bits.structureBits[i] = RA3GameObjectTemplate::kindOfBit(STRUCTURE_KINDS[i]);
		s_bits.unpacksIntoBuildingBit = RA3GameObjectTemplate::kindOfBit("UNPACKS_INTO_BUILDING");
		s_bits.scoreBit = RA3GameObjectTemplate::kindOfBit("SCORE");
		s_bits.superWeaponBit = RA3GameObjectTemplate::kindOfBit("SUPER_WEAPON");
		s_bits.ready = TRUE;
	}
	return s_bits;
}

Bool ra3DoNotScore(const Object *o)
{
	// RA3 1.12 0x008513A0 / 0x0084DF90 / 0x00857890 / 0x0084E1B0: Object+136 & 0x8000 (DO_NOT_SCORE)
	return o == nullptr || RA3WeaponStatuses::isOn(o, "DO_NOT_SCORE");
}
} // namespace

Bool ScoreKeeper::ra3PostGameStatsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_POSTGAME_STATS_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game()
		&& !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool ScoreKeeper::isRA3ScoringStructure( const ThingTemplate *tt )
{
	if (tt == nullptr)
		return FALSE;
	const RA3GameObjectTemplate &ext = RA3GameObjectTemplate::of(tt);
	if (!ext.hasKindOf())
		return tt->isKindOf(KINDOF_STRUCTURE) && tt->isKindOf(KINDOF_SCORE);
	const RA3ScoreKindBits &bits = ra3ScoreKindBits();
	if (ext.hasKindOfBit(bits.unpacksIntoBuildingBit))
		return FALSE;
	for (int i = 0; i < 13; ++i)
		if (ext.hasKindOfBit(bits.structureBits[i]))
			return TRUE;
	return FALSE;
}

Bool ScoreKeeper::isRA3ScoringUnit( const ThingTemplate *tt )
{
	if (tt == nullptr || isRA3ScoringStructure(tt))
		return FALSE;
	const RA3GameObjectTemplate &ext = RA3GameObjectTemplate::of(tt);
	if (!ext.hasKindOf())
		return tt->isKindOf(KINDOF_SCORE);
	return ext.hasKindOfBit(ra3ScoreKindBits().scoreBit);
}

Bool ScoreKeeper::isRA3SuperWeaponStructure( const ThingTemplate *tt )
{
	if (!isRA3ScoringStructure(tt))
		return FALSE;
	return RA3GameObjectTemplate::of(tt).hasKindOfBit(ra3ScoreKindBits().superWeaponBit);
}

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

ScoreKeeper::ScoreKeeper()
{
	reset(0);
}

ScoreKeeper::~ScoreKeeper()
{

}

static KindOfMaskType scoringBuildingMask;
static KindOfMaskType scoringBuildingDestroyMask;
static KindOfMaskType scoringBuildingCreateMask;

void ScoreKeeper::reset( Int playerIdx )
{
	scoringBuildingMask.set(KINDOF_STRUCTURE);
	scoringBuildingMask.set(KINDOF_SCORE);

	scoringBuildingCreateMask.set(KINDOF_STRUCTURE);
	scoringBuildingCreateMask.set(KINDOF_SCORE_CREATE);

	scoringBuildingDestroyMask.set(KINDOF_STRUCTURE);
	scoringBuildingDestroyMask.set(KINDOF_SCORE_DESTROY);

	m_totalMoneyEarned = m_totalMoneySpent = 0;
	m_totalUnitsLost = m_totalUnitsBuilt = 0;
	m_totalBuildingsLost = m_totalBuildingsBuilt = 0;
	m_totalFactionBuildingsCaptured = m_totalTechBuildingsCaptured = 0;
	m_totalBuildingsCapturedByEnemy = 0;
	m_totalStructuresSold = 0;
	m_enemyStructuresInfiltrated = 0;
	m_superWeaponsBuilt = 0;
	m_commanderPowersUsed = 0;
	m_unitAbilitiesUsed = 0;
	m_valueOfUnitsKilled = 0;
	m_valueOfUnitsLost = 0;
	m_superweaponFrames.clear();
	m_currentScore = 0;
	m_objectsBuilt.clear();
	m_objectsCaptured.clear();
	m_objectsLost.clear();
	for(int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		m_objectsDestroyed[i].clear();
		m_totalBuildingsDestroyed[i] = m_totalUnitsDestroyed[i] = 0;
	}
	m_myPlayerIdx	= playerIdx;
}

void ScoreKeeper::addObjectBuilt( const Object *o)
{
	Bool addToCount = FALSE;

	if (TheGameLogic->isScoringEnabled() == FALSE) {
		return;
	}

	if (ra3PostGameStatsOn())
	{
		// RA3 1.12 0x008513A0 (E1): 13-KindOf && !UNPACKS_INTO_BUILDING structure mask, else SCORE unit check
		if (ra3DoNotScore(o))
			return;
		const ThingTemplate *tt = o->getTemplate();
		if (isRA3ScoringStructure(tt))
		{
			++m_totalBuildingsBuilt;
			addToCount = TRUE;
			if (isRA3SuperWeaponStructure(tt))
			{
				++m_superWeaponsBuilt;
				if (m_superWeaponsBuilt > 0)
					m_superweaponFrames.push_back(TheGameLogic->getFrame());
			}
		}
		else if (isRA3ScoringUnit(tt))
		{
			++m_totalUnitsBuilt;
			addToCount = TRUE;
		}
	}
	else if(o->getTemplate()->isKindOfMulti(scoringBuildingMask, KINDOFMASK_NONE))
	{
		++m_totalBuildingsBuilt;
		addToCount = TRUE;
	}
	else if (o->getTemplate()->isKindOfMulti(scoringBuildingCreateMask, KINDOFMASK_NONE))
	{
		++m_totalBuildingsBuilt;
		addToCount = TRUE;
	}
	else if(o->getTemplate()->isKindOf(KINDOF_INFANTRY) || o->getTemplate()->isKindOf(KINDOF_VEHICLE))
	{
		if (o->getTemplate()->isKindOf(KINDOF_SCORE) || o->getTemplate()->isKindOf(KINDOF_SCORE_CREATE))
		{
			++m_totalUnitsBuilt;
			addToCount = TRUE;
		}
	}

	if(addToCount)
	{
		Int existingCount = 0;
		ObjectCountMapIt it = m_objectsBuilt.find(o->getTemplate());
		if (it != m_objectsBuilt.end())
			existingCount = it->second;
		m_objectsBuilt[o->getTemplate()] = existingCount + 1;
	}
}

Int ScoreKeeper::getTotalUnitsBuilt( KindOfMaskType validMask, KindOfMaskType invalidMask )
{
	Int count = 0;
	for (ObjectCountMapIt it = m_objectsBuilt.begin(); it != m_objectsBuilt.end(); ++it)
	{
		const ThingTemplate *theTemplate = it->first;
		Int numBuilt = it->second;
		if (theTemplate && theTemplate->isKindOfMulti(validMask, invalidMask))
			count += numBuilt;
	}
	return count;
}

Int ScoreKeeper::getTotalObjectsBuilt( const ThingTemplate *pTemplate )
{
	Int count = 0;
	for (ObjectCountMapIt it = m_objectsBuilt.begin(); it != m_objectsBuilt.end(); ++it)
	{
		const ThingTemplate *theTemplate = it->first;
		if (theTemplate && theTemplate->isEquivalentTo(pTemplate))
			++count;
	}
	return count;
}


void ScoreKeeper::removeObjectBuilt( const Object *o)
{
	if (TheGameLogic->isScoringEnabled() == FALSE) {
		return;
	}

	Bool removeFromCount = FALSE;
	if (ra3PostGameStatsOn())
	{
		// RA3 1.12 0x008513A0 (delta = -1, E1)
		if (ra3DoNotScore(o))
			return;
		const ThingTemplate *tt = o->getTemplate();
		if (isRA3ScoringStructure(tt))
		{
			if (--m_totalBuildingsBuilt < 0)
				m_totalBuildingsBuilt = 0;
			removeFromCount = TRUE;
			if (isRA3SuperWeaponStructure(tt) && --m_superWeaponsBuilt < 0)
				m_superWeaponsBuilt = 0;
		}
		else if (isRA3ScoringUnit(tt))
		{
			--m_totalUnitsBuilt;
			removeFromCount = TRUE;
		}
	}
	else if (o->getTemplate()->isKindOfMulti(scoringBuildingMask, KINDOFMASK_NONE))
	{
		--m_totalBuildingsBuilt;
		removeFromCount = TRUE;
	}
	else if (o->getTemplate()->isKindOfMulti(scoringBuildingCreateMask, KINDOFMASK_NONE))
	{
		--m_totalBuildingsBuilt;
		removeFromCount = TRUE;
	}
	else if (o->getTemplate()->isKindOf(KINDOF_INFANTRY) || o->getTemplate()->isKindOf(KINDOF_VEHICLE))
	{
		if (o->getTemplate()->isKindOf(KINDOF_SCORE) || o->getTemplate()->isKindOf(KINDOF_SCORE_CREATE))
		{
			--m_totalUnitsBuilt;
			removeFromCount = TRUE;
		}
	}

	if (removeFromCount)
	{
		Int existingCount = 0;
		ObjectCountMapIt it = m_objectsBuilt.find(o->getTemplate());
		if (it != m_objectsBuilt.end())
			existingCount = it->second;
		const Int nextCount = existingCount - 1;
		m_objectsBuilt[o->getTemplate()] = (ra3PostGameStatsOn() && nextCount < 0) ? 0 : nextCount;
	}
}

void ScoreKeeper::addObjectCaptured( const Object *o )
{
	if (TheGameLogic->isScoringEnabled() == FALSE) {
		return;
	}

	Bool addToCount = FALSE;
	if(o->getTemplate()->isKindOf(KINDOF_STRUCTURE))
	{
		if (o->getTemplate()->isKindOf(KINDOF_SCORE))
		{
			++m_totalFactionBuildingsCaptured;
		}
		else
		{
			++m_totalTechBuildingsCaptured;
		}
		addToCount = TRUE;
	}

	if(addToCount)
	{
		Int existingCount = 0;
		ObjectCountMapIt it = m_objectsCaptured.find(o->getTemplate());
		if (it != m_objectsCaptured.end())
			existingCount = it->second;
		m_objectsCaptured[o->getTemplate()] = existingCount + 1;
	}
}

void ScoreKeeper::addObjectCapturedByEnemy( const Object *o )
{
	// RA3 1.12 0x0084DF60 / 0x0083F9A0 (E1)
	if (!ra3PostGameStatsOn() || TheGameLogic->isScoringEnabled() == FALSE || ra3DoNotScore(o))
		return;
	if (o->getTemplate() && o->getTemplate()->isKindOf(KINDOF_STRUCTURE))
		++m_totalBuildingsCapturedByEnemy;
}

void ScoreKeeper::addStructureSold( const Object *o )
{
	// RA3 1.12 0x0054E400 -> 0x0084E1B0 / 0x0083F9D0 (E1)
	if (!ra3PostGameStatsOn() || TheGameLogic->isScoringEnabled() == FALSE || ra3DoNotScore(o))
		return;
	++m_totalStructuresSold;
}

void ScoreKeeper::addEnemyStructureInfiltrated( Int delta )
{
	// RA3 1.12 0x008399D0 (+220, E1)
	if (!ra3PostGameStatsOn() || TheGameLogic->isScoringEnabled() == FALSE)
		return;
	m_enemyStructuresInfiltrated += delta;
}

void ScoreKeeper::addCommanderPowerUsed( Int delta )
{
	// RA3 1.12 0x00839970 (+236, E1)
	if (!ra3PostGameStatsOn() || TheGameLogic->isScoringEnabled() == FALSE)
		return;
	m_commanderPowersUsed += delta;
}

void ScoreKeeper::addUnitAbilityUsed( Int delta )
{
	// RA3 1.12 0x00839990 (+240, E1)
	if (!ra3PostGameStatsOn() || TheGameLogic->isScoringEnabled() == FALSE)
		return;
	m_unitAbilitiesUsed += delta;
}



void ScoreKeeper::addObjectDestroyed( const Object *o)
{

	if (TheGameLogic->isScoringEnabled() == FALSE) {
		return;
	}

	Int playerIdx = o->getControllingPlayer()->getPlayerIndex();

	Bool addToCount = FALSE;
	if (ra3PostGameStatsOn())
	{
		// RA3 1.12 0x00857890 (E1): unit kills also accumulate template BuildCost (+772) into m_valueOfUnitsKilled (+312)
		if (ra3DoNotScore(o))
			return;
		const ThingTemplate *tt = o->getTemplate();
		if (isRA3ScoringStructure(tt))
		{
			if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)))
			{
				++m_totalBuildingsDestroyed[playerIdx];
				addToCount = TRUE;
			}
		}
		else if (isRA3ScoringUnit(tt))
		{
			if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)))
			{
				++m_totalUnitsDestroyed[playerIdx];
				m_valueOfUnitsKilled += RA3ObjectResourceInfo::of(tt).getBuildCost();
				addToCount = TRUE;
			}
		}
	}
	else if(o->getTemplate()->isKindOfMulti(scoringBuildingMask, KINDOFMASK_NONE))
	{
		if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))) {
			++m_totalBuildingsDestroyed[playerIdx];
			addToCount = TRUE;
		}
	}
	else if (o->getTemplate()->isKindOfMulti(scoringBuildingDestroyMask, KINDOFMASK_NONE))
	{
		if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))) {
			++m_totalBuildingsDestroyed[playerIdx];
			addToCount = TRUE;
		}
	}
	else if(o->getTemplate()->isKindOf(KINDOF_INFANTRY) || o->getTemplate()->isKindOf(KINDOF_VEHICLE))
	{
		if (o->getTemplate()->isKindOf(KINDOF_SCORE) || o->getTemplate()->isKindOf(KINDOF_SCORE_DESTROY))
		{
			if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))) {
				m_totalUnitsDestroyed[playerIdx]++;
				addToCount = TRUE;
			}
		}
	}

	if(addToCount)
	{
		Int existingCount = 0;
		ObjectCountMapIt it = m_objectsDestroyed[playerIdx].find(o->getTemplate());
		if (it != m_objectsDestroyed[playerIdx].end())
			existingCount = it->second;
		m_objectsDestroyed[playerIdx][o->getTemplate()] = existingCount + 1;
	}
}

void ScoreKeeper::addObjectLost( const Object *o )
{
	if (TheGameLogic->isScoringEnabled() == FALSE) {
		return;
	}

	Bool addToCount = FALSE;
	if (ra3PostGameStatsOn())
	{
		// RA3 1.12 0x0084DF90 (E1): unit losses also accumulate template BuildCost (+772) into m_valueOfUnitsLost (+316)
		if (ra3DoNotScore(o))
			return;
		const ThingTemplate *tt = o->getTemplate();
		if (isRA3ScoringStructure(tt))
		{
			if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)))
			{
				++m_totalBuildingsLost;
				addToCount = TRUE;
			}
		}
		else if (isRA3ScoringUnit(tt))
		{
			if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)))
			{
				++m_totalUnitsLost;
				m_valueOfUnitsLost += RA3ObjectResourceInfo::of(tt).getBuildCost();
				addToCount = TRUE;
			}
		}
	}
	else if(o->getTemplate()->isKindOfMulti(scoringBuildingMask, KINDOFMASK_NONE))
	{
		if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))) {
			++m_totalBuildingsLost;
			addToCount = TRUE;
		}
	}
	else if (o->getTemplate()->isKindOfMulti(scoringBuildingDestroyMask, KINDOFMASK_NONE))
	{
		if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))) {
			++m_totalBuildingsLost;
			addToCount = TRUE;
		}
	}
	else if(o->getTemplate()->isKindOf(KINDOF_INFANTRY) || o->getTemplate()->isKindOf(KINDOF_VEHICLE))
	{
		if (o->getTemplate()->isKindOf(KINDOF_SCORE) || o->getTemplate()->isKindOf(KINDOF_SCORE_DESTROY))
		{
			if (!(o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))) {
				++m_totalUnitsLost;
				addToCount = TRUE;
			}
		}
	}

	if(addToCount)
	{
		Int existingCount = 0;
		ObjectCountMapIt it = m_objectsLost.find(o->getTemplate());
		if (it != m_objectsLost.end())
			existingCount = it->second;
		m_objectsLost[o->getTemplate()] = existingCount + 1;
	}
}

Int ScoreKeeper::calculateScore()
{
	Int score = 0;
	score += m_totalUnitsBuilt * 100;
	score += m_totalMoneyEarned;
	score += m_totalBuildingsBuilt * 100;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		if(i == m_myPlayerIdx)
			continue;
		score += m_totalUnitsDestroyed[i] * 100;
		score += m_totalBuildingsDestroyed[i] * 100;
	}

	m_currentScore = score;
	return m_currentScore;

}

//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

Int ScoreKeeper::getTotalBuildingsDestroyed()
{
	int count = 0;
	for (int i = 0; i< MAX_PLAYER_COUNT; ++i)
	{
	// Design change, display even if we killed our own
//		if(i == m_myPlayerIdx)
//			continue;
		count += m_totalBuildingsDestroyed[i];
		//for (ObjectCountMapIt it = m_objectsDestroyed[i].begin(); it != m_objectsDestroyed[i].end(); ++it)
		//		{
		//
		//			count += it->second;
		//		}

	}
	return count;
}
Int ScoreKeeper::getTotalUnitsDestroyed()
{
	int count = 0;
	for (int i = 0; i< MAX_PLAYER_COUNT; ++i)
	{
	// Design change, display even if we killed our own
//		if(i == m_myPlayerIdx)
//			continue;
		count += m_totalUnitsDestroyed[i];
//		for (ObjectCountMapIt it = m_objectsDestroyed[i].begin(); it != m_objectsDestroyed[i].end(); ++it)
//		{
//		}
	}
	return count;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void ScoreKeeper::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer of an object count map
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void ScoreKeeper::xferObjectCountMap( Xfer *xfer, ObjectCountMap *map )
{

	// sanity
	if( map == nullptr )
	{

		DEBUG_CRASH(( "xferObjectCountMap - Invalid map parameter" ));
		throw SC_INVALID_DATA;

	}

	// version info
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// size of the map
	UnsignedShort mapSize = map->size();
	xfer->xferUnsignedShort( &mapSize );

	// map data
	Int count;
	const ThingTemplate *thingTemplate;
	AsciiString thingTemplateName;
	if( xfer->getXferMode() == XFER_SAVE )
	{
		ObjectCountMapIt it;

		// save all entries
		for( it = map->begin(); it != map->end(); ++it )
		{

			// thing template
			thingTemplate = it->first;
			thingTemplateName = thingTemplate->getName();
			xfer->xferAsciiString( &thingTemplateName );

			// the count
			count = it->second;
			xfer->xferInt( &count );

		}

	}
	else
	{

		// read all entries
		for( UnsignedShort i = 0; i < mapSize; ++i )
		{

			// read thing template name
			xfer->xferAsciiString( &thingTemplateName );
			thingTemplate = TheThingFactory->findTemplate( thingTemplateName );
			if( thingTemplate == nullptr )
			{

				DEBUG_CRASH(( "xferObjectCountMap - Unknown thing template '%s'", thingTemplateName.str() ));
				throw SC_INVALID_DATA;

			}

			// read count
			xfer->xferInt( &count );

			// add to map
			(*map)[ thingTemplate ] = count;

		}

	}

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void ScoreKeeper::xfer( Xfer *xfer )
{

	// version (Zero Hour saves remain v1 untouched; RA3 mode reads v1/v2 and writes v2)
	XferVersion currentVersion = (TheGlobalData && TheGlobalData->m_ra3Only) ? 2 : 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// money earned
	xfer->xferInt( &m_totalMoneyEarned );

	// money spent
	xfer->xferInt( &m_totalMoneySpent );

	// units destroyed
	xfer->xferPlayerArray( m_totalUnitsDestroyed, sizeof( Int ) );

	// units built
	xfer->xferInt( &m_totalUnitsBuilt );

	// units lost
	xfer->xferInt( &m_totalUnitsLost );

	// buildings destroyed
	xfer->xferPlayerArray( m_totalBuildingsDestroyed, sizeof( Int ) );

	// buildings built
	xfer->xferInt( &m_totalBuildingsBuilt );

	// buildings lost
	xfer->xferInt( &m_totalBuildingsLost );

	// tech buildings captured
	xfer->xferInt( &m_totalTechBuildingsCaptured );

	// faction buildings captured
	xfer->xferInt( &m_totalFactionBuildingsCaptured );

	// current score
	xfer->xferInt( &m_currentScore );

	// player index
	xfer->xferInt( &m_myPlayerIdx );

	// objects built
	xferObjectCountMap( xfer, &m_objectsBuilt );

	// objects destroyed
	UnsignedShort destroyedArraySize;
	xfer->xferPlayerArrayLength( &destroyedArraySize );
	for( UnsignedShort i = 0; i < destroyedArraySize; ++i )
	{

		// xfer map data
		xferObjectCountMap( xfer, &m_objectsDestroyed[ i ] );

	}

	// objects lost
	xferObjectCountMap( xfer, &m_objectsLost );

	// objects captured
	xferObjectCountMap( xfer, &m_objectsCaptured );

	if( version >= 2 )
	{
		xfer->xferInt( &m_totalBuildingsCapturedByEnemy );
		xfer->xferInt( &m_totalStructuresSold );
		xfer->xferInt( &m_enemyStructuresInfiltrated );
		xfer->xferInt( &m_superWeaponsBuilt );
		xfer->xferInt( &m_commanderPowersUsed );
		xfer->xferInt( &m_unitAbilitiesUsed );
		xfer->xferInt( &m_valueOfUnitsKilled );
		xfer->xferInt( &m_valueOfUnitsLost );
		UnsignedShort swCount = static_cast<UnsignedShort>( m_superweaponFrames.size() );
		xfer->xferUnsignedShort( &swCount );
		if( xfer->getXferMode() == XFER_LOAD )
			m_superweaponFrames.resize( swCount );
		for( UnsignedShort i = 0; i < swCount; ++i )
			xfer->xferUnsignedInt( &m_superweaponFrames[ i ] );
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void ScoreKeeper::loadPostProcess()
{

}
