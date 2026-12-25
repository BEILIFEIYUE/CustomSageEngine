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

// RA3AIUpdateRest.cpp -- what a Red Alert 3 unit attacks, its attitude and stance, and what it is doing now.
// The addresses are Red Alert 3 1.12's (its AI's main table: C48670).

#include "PreRTS.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::isIdle() const
{
	const AIStateMachine *machine = getStateMachine();
	return machine->aiStateTypeOf( machine->getCurrentStateID() ) == AI_IDLE || machine->isInIdleState();
}

/// (6D9520) the current state's answer; TRUE without a state
Bool RA3AIUpdateInterface::isAttacking() const
{
	return getStateMachine()->isInAttackState();
}

Bool RA3AIUpdateInterface::isBusy() const
{
	return getStateMachine()->isInBusyState();
}

/// (70D740) it is attacking (status 24) with a weapon that may hit mines
Bool RA3AIUpdateInterface::isClearingMines() const
{
	const Object *obj = getObject();
	if (!obj->testStatus( OBJECT_STATUS_IS_ATTACKING ))
		return FALSE;
	const Weapon *weapon = obj->getCurrentWeapon();
	return weapon != nullptr && (weapon->getAntiMask() & WEAPON_ANTI_MINE) != 0;
}

/// what it is on its way into
Object *RA3AIUpdateInterface::getEnterTarget()
{
	const AIStateType state = getAIStateType();
	if (state != AI_ENTER && state != AI_GUARD_TUNNEL_NETWORK && state != AI_GET_REPAIRED)
		return nullptr;
	return getStateMachine()->getGoalObject();
}

/// (6EF560) woken for the next frame, unless it is in its own update
void RA3AIUpdateInterface::friend_notifyStateMachineChanged()
{
	wakeUpNow();
}

/// (73AFB0)
void RA3AIUpdateInterface::markAsDead()
{
	m_isAiDead = TRUE;
	getObject()->setEffectivelyDead( TRUE );
	wakeUpNow();
}

/// (73ACA0) the crate is forgotten and nothing is picked up: the original clears the ID and then has none to look for
Object *RA3AIUpdateInterface::checkForCrateToPickup()
{
	m_crateCreated = INVALID_ID;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (831880, 835720) the target of the AI's own record (AI+484); nobody is told that he is a target
void RA3AIUpdateInterface::setCurrentVictim( const Object *victim )
{
	m_currentVictimID = victim != nullptr ? victim->getID() : INVALID_ID;
}

Object *RA3AIUpdateInterface::getCurrentVictim() const
{
	return m_currentVictimID != INVALID_ID ? TheGameLogic->findObjectByID( m_currentVictimID ) : nullptr;
}

/// (AI+50: 721AD0 writes it, 525720 reads it)
void RA3AIUpdateInterface::setLastCommandSource( CommandSourceType source )
{
	m_lastCommandSource = source;
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::setNextMoodCheckTime( UnsignedInt frame )
{
	m_nextMoodCheckTime = frame;
	m_randomlyOffsetMoodCheck = FALSE;
}

void RA3AIUpdateInterface::setAttitude( AttitudeType attitude )
{
	m_attitude = attitude;
}

AttitudeType RA3AIUpdateInterface::getAttitude() const
{
	return m_attitude;
}

/// who controls it, its attitude (a computer player's unit only) and its kind, for the engine's shared code
UnsignedInt RA3AIUpdateInterface::getMoodMatrixValue() const
{
	const Player *player = getObject()->getControllingPlayer();
	if (getStateMachine() == nullptr || player == nullptr)
		return 0;

	UnsignedInt value = MM_Controller_Player;
	if (player->getPlayerType() != PLAYER_HUMAN)
	{
		value = MM_Controller_AI;
		switch (getAttitude())
		{
			case ATTITUDE_SLEEP:			value |= MM_Mood_Sleep; break;
			case ATTITUDE_PASSIVE:		value |= MM_Mood_Passive; break;
			case ATTITUDE_ALERT:			value |= MM_Mood_Alert; break;
			case ATTITUDE_AGGRESSIVE:	value |= MM_Mood_Aggressive; break;
			default:									value |= MM_Mood_Normal; break;
		}
	}

	if (getLocomotorSetValidSurfaces() & LOCOMOTORSURFACE_AIR)
		return value | MM_UnitType_Air;
	return value | (m_turretAI[0] != nullptr ? MM_UnitType_Turreted : MM_UnitType_NonTurreted);
}

/// whether it may do this, and how it looks for targets meanwhile
UnsignedInt RA3AIUpdateInterface::getMoodMatrixActionAdjustment( MoodMatrixAction action ) const
{
	// (a squad's member not shown on its own goes by its squad)
	if (getObject()->isKindOf( KINDOF_INFANTRY ) && getObject()->isKindOf( KINDOF_IGNORED_IN_GUI ))
		return MAA_Action_Ok;

	const UnsignedInt mood = getMoodMatrixValue();

	// idle: by its stance, whoever controls it. HOLD_FIRE takes no target by itself (7640F0: its record and its turrets' closed, 836840)
	if (TheGlobalData->m_ra3Only && action == MM_Action_Idle && mood != 0)
	{
		if (m_unitStance == UNIT_STANCE_HOLD_FIRE)
			return MAA_Action_Ok | MAA_Affect_Range_IgnoreAll;
		if (m_unitStance == UNIT_STANCE_AGGRESSIVE)
			return MAA_Action_Ok | MAA_Affect_Range_Aggressive;
		return MAA_Action_Ok;
	}

	if ((mood & MM_Controller_AI) == 0)
		return MAA_Action_Ok;

	const Bool moves = action == MM_Action_Move;
	switch (mood & MM_Mood_Bitmask)
	{
		case MM_Mood_Sleep:
			return (action == MM_Action_Idle ? MAA_Action_Ok : MAA_Action_To_Idle) | MAA_Affect_Range_IgnoreAll;
		case MM_Mood_Passive:
			return MAA_Action_Ok | (action == MM_Action_Idle || moves ? MAA_Affect_Range_WaitForAttack : 0);
		case MM_Mood_Alert:
			return action == MM_Action_Attack ? MAA_Action_Ok : (moves ? MAA_Action_To_AttackMove : MAA_Action_Ok) | MAA_Affect_Range_Alert;
		case MM_Mood_Aggressive:
			return action == MM_Action_Attack ? MAA_Action_Ok : (moves ? MAA_Action_To_AttackMove : MAA_Action_Ok) | MAA_Affect_Range_Aggressive;
		default:
			return MAA_Action_Ok;
	}
}

//-------------------------------------------------------------------------------------------------
static const char *const s_unitStanceNames[RA3AIUpdateInterface::UNIT_STANCE_COUNT] =
{
	"GUARD", "AGGRESSIVE", "HOLD_POSITION", "HOLD_FIRE"
};

Int RA3AIUpdateInterface::unitStanceByName( const char *name )
{
	if (name != nullptr)
		for (Int i = 0; i < UNIT_STANCE_COUNT; ++i)
			if (!stricmp( name, s_unitStanceNames[i] ))
				return i;
	return -1;
}

const char *RA3AIUpdateInterface::unitStanceName( Int stance )
{
	return stance >= 0 && stance < UNIT_STANCE_COUNT ? s_unitStanceNames[stance] : "";
}

/** its stance (the original keeps it in StancesBehavior, +38: 7640F0): GUARD, the default, takes targets as far as it sees, goes after
	them a little way and comes back; AGGRESSIVE goes after them; HOLD_POSITION takes those in its weapons' range and never moves for
	them; HOLD_FIRE takes none by itself, and does not shoot back */
void RA3AIUpdateInterface::setUnitStance( Int stance )
{
	if (stance < 0 || stance >= UNIT_STANCE_COUNT)
		return;
	m_unitStance = stance;
	setAllowedToChase( stance == UNIT_STANCE_AGGRESSIVE );
	setAttitude( stance == UNIT_STANCE_AGGRESSIVE ? ATTITUDE_AGGRESSIVE :
	             stance == UNIT_STANCE_HOLD_FIRE ? ATTITUDE_PASSIVE : ATTITUDE_NORMAL );
}

Bool RA3AIUpdateInterface::setUnitStance( const char *stance )
{
	const Int number = unitStanceByName( stance );
	if (number < 0)
		return FALSE;
	setUnitStance( number );
	return TRUE;
}
