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

// FILE: RA3PlayerEconomy.cpp
// Desc: Red Alert 3's player (RA3Player.h): what he may build, his radar and power, his difficulty

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/PlayerList.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RA3Player.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GameLogicExtension.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"
#include "GameNetwork/GameInfo.h"
#include <algorithm>
#include <climits>
#include <cstdio>

// CustomSageEngine (SAGE 2.0, 12-24: the player cut from Zero Hour's; claude_docs 07_player_a.md) where Red Alert 3's player is not Zero Hour's;
// each =1: as before
// RADAR_PRODUCER: 845B10 looks at each object with a RadarBehavior, one that is disabled gives none, and one who looks on or is out has
// radar. Before: their number, disabled or not
Bool RA3Player::radarProducersOn()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_RADAR_PRODUCER_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
// CANBUILD: 8451F0 has only one of a UNIQUE_UNIT; 546680 asks for the prerequisites of a Buildable 0 only, 54C760 and 6F48F0 for the most
// there may be of any. Before: Buildable 1 ended there, 3 had prerequisites
static Bool canBuildOn()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_CANBUILD_OLD" );
	return Sage::isRedAlert3Family() && !( old != nullptr && old[0] == '1' );
}
// AI_UPGRADE: 83BAD0 gives a computer's object the upgrade of its difficulty. Before: Generals' flags in a mission, which nothing reads
static Bool aiUpgradeOn()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_AI_UPGRADE_OLD" );
	return Sage::isRedAlert3Family() && !( old != nullptr && old[0] == '1' );
}

//=============================================================================
/** (845250, E1) what he is allowed, then Buildable: 2 no, 3 for the computer's players only. The original's callers ask for the
	* prerequisites (546680) and the most there may be (549740) themselves; ours ask only this */
Bool RA3Player::canBuild( const ThingTemplate *tmplate ) const
{
	if (!tmplate || !allowedToBuild( tmplate ))
		return FALSE;
	const Bool on = canBuildOn();
	const BuildableStatus buildable = RA3GameObjectTemplate::buildableOf( tmplate );
	if (buildable == BSTATUS_NO)
		return FALSE;
	if (buildable == BSTATUS_IGNORE_PREREQUISITES && !on)
		return TRUE;
	if (buildable == BSTATUS_ONLY_BY_AI && getPlayerType() != PLAYER_COMPUTER)
		return FALSE;
	if (on && hasUnique( tmplate ))
		return FALSE;

	Bool prereqsOK = (on && buildable != BSTATUS_YES) || hasPrerequisitesFor( tmplate );
#if defined(RTS_DEBUG)
	if (ignoresPrereqs())
		prereqsOK = TRUE;
#endif
	return prereqsOK && canBuildMoreOfType( tmplate );
}

//=============================================================================
struct UniqueCount
{
	const ThingTemplate *what;
	Int count;
};

/// (83B280, E1) equivalent, not dead, not CLONED; one being built counts
static void countUnique( Object *obj, void *userData )
{
	UniqueCount *u = static_cast<UniqueCount *>( userData );
	if (obj->getTemplate()->isEquivalentTo( u->what ) && !obj->isEffectivelyDead() && !RA3WeaponStatuses::isOn( obj, "CLONED" ))
		++u->count;
}

/// (8451F0, E1) a UNIQUE_UNIT (KindOf 215) of which he has one
Bool RA3Player::hasUnique( const ThingTemplate *tmplate ) const
{
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_unique = -1;
	if (s_kinds != Sage::KindOfNames)
	{
		s_kinds = Sage::KindOfNames;
		s_unique = RA3GameObjectTemplate::kindOfBit( "UNIQUE_UNIT" );
	}
	if (!RA3GameObjectTemplate::of( tmplate ).hasKindOfBit( s_unique ))
		return FALSE;
	UniqueCount u = { tmplate, 0 };
	iterateObjects( countUnique, &u );
	return u.count > 0;
}

//=============================================================================
/// (8389A0, E1) his computer's (+140, its +60), else the script engine's
GameDifficulty RA3Player::getPlayerDifficulty() const
{
	return m_ai ? m_ai->getAIDifficulty() : TheScriptEngine->getGlobalDifficulty();
}

//=============================================================================
/// the slot he plays, -1 none. While the players are being made (their computers with them) the list does not know it yet: by his name
Int RA3Player::slotOf( const Player *player )
{
	const Int known = ThePlayerList->getSlotIndex( player->getPlayerIndex() );
	if (known >= 0 || TheGameInfo == nullptr)
		return known;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = TheGameInfo->getConstSlot( i );
		if (slot != nullptr && slot->isOccupied() &&
				TheNameKeyGenerator->nameToKey( GameLogicExtension::current().getSlotPlayerName( *TheGameInfo, i ) ) == player->getPlayerNameKey())
			return i;
	}
	return -1;
}

//=============================================================================
/// Red Alert 3's difficulty (RA3AI::Difficulty, 3 brutal) of the slot he plays, else getPlayerDifficulty
Int RA3Player::aiLevel() const
{
	const Int slot = slotOf( this );
	const GameSlot *gs = TheGameInfo && slot >= 0 && slot < MAX_SLOTS ? TheGameInfo->getConstSlot( slot ) : nullptr;
	return gs && gs->isAI() && gs->getAILevel() >= 0 ? gs->getAILevel() : (Int)getPlayerDifficulty();
}

//=============================================================================
/** (83BAD0, E1) an object of a playable side that no human plays gets the upgrade of the difficulty: his computer's in a skirmish or
	* on a network (4D4590), else the game's. The data has no brutal one, and no module that asks for the others */
void RA3Player::giveAIUpgrade( Object *obj ) const
{
	if (getPlayerType() == PLAYER_HUMAN || !isPlayableSide() || TheRA3UpgradeCenter == nullptr)
		return;
	static const char *const LEVELS[] = { "Easy", "Medium", "Hard", "Brutal" };
	const Bool many = m_ai != nullptr && !TheGameLogic->isInSinglePlayerGame() && !TheGameLogic->isInShellGame();
	const Int level = many ? aiLevel() : (Int)TheScriptEngine->getGlobalDifficulty();
	if (level < 0 || level >= (Int)ARRAY_SIZE( LEVELS ))
		return;
	AsciiString name;
	name.format( "Upgrade_%sAI%sPlayer", LEVELS[level], many ? "Multi" : "Single" );
	RA3ObjectExtension::giveUpgrade( obj, TheRA3UpgradeCenter->findUpgrade( name ) );
}

//=============================================================================
/// (CSE_RA3_AI_UPGRADE_OLD=1, and the other games: not looked up yet) the flags of a mission's difficulty, which no weapon asks for
void RA3Player::friend_applyDifficultyBonusesForObject( Object *obj, Bool apply ) const
{
	if (aiUpgradeOn())
	{
		if (apply)
			giveAIUpgrade( obj );
		return;
	}
	if (!TheGameLogic->isInSinglePlayerGame())
		return;
	static const WeaponBonusConditionType FLAGS[PLAYERTYPE_COUNT][DIFFICULTY_COUNT] =
	{
		{ WEAPONBONUSCONDITION_SOLO_HUMAN_EASY, WEAPONBONUSCONDITION_SOLO_HUMAN_NORMAL, WEAPONBONUSCONDITION_SOLO_HUMAN_HARD },
		{ WEAPONBONUSCONDITION_SOLO_AI_EASY, WEAPONBONUSCONDITION_SOLO_AI_NORMAL, WEAPONBONUSCONDITION_SOLO_AI_HARD }
	};
	const WeaponBonusConditionType flag = FLAGS[getPlayerType()][getPlayerDifficulty()];
	if (apply)
		obj->setWeaponBonusCondition( flag );
	else
		obj->clearWeaponBonusCondition( flag );
}

//=============================================================================
/** (845320, E1) each of his objects hears of it (841E40: getPowerDisableFunc), then the player's own: 845B10 has no radar while his
	* power is out, if his PlayerTemplate says so (+184, powerOutageStopsRadar) */
void RA3Player::onPowerBrownOutChange( Bool brownOut )
{
	const Bool had = hasRadar();
	forUnitsAndBuildings( getPowerDisableFunc(), &brownOut );
	m_radarDisabled = brownOut && powerOutageStopsRadar();
	ra3RadarEdge( had );
}

//=============================================================================
/// (845B10, E1) not while his power is out; then any producer there is that nothing disables
Bool RA3Player::hasRadarSource() const
{
	if (m_radarDisabled)
		return FALSE;
	if (!radarProducersOn())
		return m_radarCount > 0;
	for (ObjectID id : m_radarProducers)
		if (const Object *obj = TheGameLogic->findObjectByID( id ))
			if (!obj->isDisabled())
				return TRUE;
	return FALSE;
}

//=============================================================================
/// (84D920, E1) once each, in the order they came. (The sound: 7D31AE)
void RA3Player::addRadarProducer( ObjectID id )
{
	const Bool known = std::count( m_radarProducers.begin(), m_radarProducers.end(), id ) != 0;
	if (known)
		return;
	const Bool had = hasRadar();
	m_radarProducers.push_back( id );
	m_radarCount = (Int)m_radarProducers.size();
	ra3RadarEdge( had );
}

//=============================================================================
/// (84A580, E1) those after it move up
void RA3Player::removeRadarProducer( ObjectID id )
{
	const Bool had = hasRadar();
	const size_t before = m_radarProducers.size();
	m_radarProducers.erase( std::remove( m_radarProducers.begin(), m_radarProducers.end(), id ), m_radarProducers.end() );
	if (m_radarProducers.size() == before)
		return;
	m_radarCount = (Int)m_radarProducers.size();
	ra3RadarEdge( had );
}

//=============================================================================
/// (838B20, E1) UnitAISettings' ValuePerSupplyBox (+8); a miner's load has a worth of its own here (RA3QueueDockBehavior)
UnsignedInt RA3Player::getSupplyBoxValue()
{
	return TheGlobalData->m_baseValuePerSupplyBox;
}
