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
#include "Common/GlobalData.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"
#include <climits>

//=============================================================================
/** (845250, E1) what he is allowed, then Buildable: 2 no, 3 for the computer's players only. The original's callers ask for the
	* prerequisites (546680) and the most there may be (549740) themselves; ours ask only this */
Bool RA3Player::canBuild( const ThingTemplate *tmplate ) const
{
	if (!tmplate || !allowedToBuild( tmplate ))
		return FALSE;
	const BuildableStatus buildable = tmplate->getBuildable();
	if (buildable == BSTATUS_NO)
		return FALSE;
	if (buildable == BSTATUS_IGNORE_PREREQUISITES)
		return TRUE;
	if (buildable == BSTATUS_ONLY_BY_AI && getPlayerType() != PLAYER_COMPUTER)
		return FALSE;

	Bool prereqsOK = hasPrerequisitesFor( tmplate );
#if defined(RTS_DEBUG)
	if (ignoresPrereqs())
		prereqsOK = TRUE;
#endif
	return prereqsOK && canBuildMoreOfType( tmplate );
}

//=============================================================================
/// (8389A0, E1) his computer's (+140, its +60), else the script engine's
GameDifficulty RA3Player::getPlayerDifficulty() const
{
	return m_ai ? m_ai->getAIDifficulty() : TheScriptEngine->getGlobalDifficulty();
}

//=============================================================================
/// The flags of a mission's difficulty, which no weapon of this game asks for
void RA3Player::friend_applyDifficultyBonusesForObject( Object *obj, Bool apply ) const
{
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
	iterateObjects( getPowerDisableFunc(), &brownOut );
	m_radarDisabled = brownOut && powerOutageStopsRadar();
	ra3RadarEdge( had );
}

//=============================================================================
Bool RA3Player::hasRadarSource() const
{
	return !m_radarDisabled && m_radarCount > 0;
}

//=============================================================================
void RA3Player::addRadar( Bool )
{
	const Bool had = hasRadar();
	++m_radarCount;
	ra3RadarEdge( had );
}

//=============================================================================
void RA3Player::removeRadar( Bool )
{
	const Bool had = hasRadar();
	--m_radarCount;
	ra3RadarEdge( had );
}

//=============================================================================
/// (838B20, E1) UnitAISettings' ValuePerSupplyBox (+8); a miner's load has a worth of its own here (RA3QueueDockBehavior)
UnsignedInt RA3Player::getSupplyBoxValue()
{
	return TheGlobalData->m_baseValuePerSupplyBox;
}
