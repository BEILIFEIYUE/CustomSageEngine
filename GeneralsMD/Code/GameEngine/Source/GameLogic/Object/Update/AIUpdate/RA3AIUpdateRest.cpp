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
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/Weapon.h"

/// as Red Alert 3 1.12 does it, unless this switch says as before; Command & Conquer 3 and Kane's Wrath: not read yet, as before
static Bool asRedAlert3( const char *old )
{
	return !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (76C560) the dead are idle, and so is one without a state. CSE_RA3_IDLE_DEAD_OLD=1: the dead by their state, as before
Bool RA3AIUpdateInterface::isIdle() const
{
	if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_IDLE_DEAD_OLD") ) && getObject()->isEffectivelyDead())
		return TRUE;
	const AIStateMachine *machine = getStateMachine();
	return machine->aiStateTypeOf( machine->getCurrentStateID() ) == AI_IDLE || machine->isInIdleState();
}

/// (6D9520) the current state's answer; TRUE without a state
Bool RA3AIUpdateInterface::isAttacking() const
{
	return getStateMachine()->isInAttackState();
}

/// (6D9540, 7F0300, 601780) its state or its temporary state is busy. CSE_RA3_BUSY_TEMP_OLD=1: its state alone, as before
Bool RA3AIUpdateInterface::isBusy() const
{
	const AIStateMachine *machine = getStateMachine();
	const StateID temporary = machine->getTemporaryState();
	if (temporary != INVALID_STATE_ID && machine->aiStateTypeOf( temporary ) == AI_BUSY && asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_BUSY_TEMP_OLD") ))
		return TRUE;
	return getStateMachine()->isInBusyState();
}

/// +528, 70D740 (E1): it is attacking (status 24), it has a weapon in use (6F7C60, else 6F7C10), and that one's AntiMask has the mines (0x200)
Bool RA3AIUpdateInterface::isClearingMines() const
{
	const Object *me = getObject();
	const Weapon *inUse = me->testStatus( OBJECT_STATUS_IS_ATTACKING ) ? me->getCurrentWeapon() : nullptr;
	return inUse != nullptr && BitIsSet( inUse->getAntiMask(), WEAPON_ANTI_MINE );
}

/// (6F0380) what it is on its way into: its goal, in the states 15, 24, 25, 43, 47, 50 and 54 (the temporary one first) or with the
/// status ENTERING_GOAL (97). CSE_RA3_ENTER_TARGET_OLD=1: 15 and 24 alone, as before
Object *RA3AIUpdateInterface::getEnterTarget()
{
	if (RA3StateMachine::usedFor( getObject() ) && asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_ENTER_TARGET_OLD") ))
	{
		AIStateMachine *machine = getStateMachine();
		if (machine == nullptr)
			return nullptr;
		StateID state = machine->getTemporaryState();
		if (state == INVALID_STATE_ID)
			state = machine->getCurrentStateID();
		// (2000 + AI_GET_REPAIRED: the engine's own state, not one of the original's)
		const Bool enters = getAIStateType() == AI_GET_REPAIRED || state == RA3States::ENTER || state == RA3States::GUARD_TUNNEL_NETWORK || state == 25 || state == 43 ||
			state == 47 || state == 50 || state == RA3States::MOVE_TO_GOAL_AND_ENTER;
		return enters || RA3WeaponStatuses::isOn( getObject(), "ENTERING_GOAL" ) ? machine->getGoalObject() : nullptr;
	}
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
void RA3AIUpdateInterface::ra3ForgetLastTarget()
{
	if (!RA3TargetRecord::on())
		return;
	if (RA3TargetRecord *own = ra3TargetRecord())
		own->forgetLast();
	for (TurretAI *each : m_turretAI)
		if (RA3TurretAI *turret = each != nullptr ? RA3TurretAI::of( each ) : nullptr)
			if (RA3TargetRecord *chooser = turret->ra3TargetRecord())
				chooser->forgetLast();
}

/// (717480 with no target -> 6F8A20, E1) the weapons on its turrets count their shots at one target (741F10) from none again
void RA3AIUpdateInterface::ra3ForgetShots()
{
	if (!RA3TargetRecord::on() || !ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_SHOTS_FORGOTTEN_OLD") ))
		return;
	for (Int slot = 0; slot < getObject()->getWeaponSlotCount(); ++slot)
	{
		const RA3TurretAI *turret = ra3SlotTurretFor( (WeaponSlotType)slot );
		RA3Weapon *weapon = turret != nullptr && turret->ra3TargetRecord() != nullptr ?
			RA3Weapon::of( getObject()->getWeaponInWeaponSlot( (WeaponSlotType)slot ) ) : nullptr;
		if (weapon != nullptr)
			weapon->ra3LeftAim();
	}
}

void RA3AIUpdateInterface::setCurrentVictim( const Object *victim )
{
	m_currentVictimID = victim != nullptr ? victim->getID() : INVALID_ID;
	if (!RA3TargetRecord::on())
		return;
	// (717480, E1) its chooser's and each turret's
	RA3TargetRecord *own = ra3TargetRecord();
	Bool changed = FALSE;
	for (Int i = -1; i < MAX_TURRETS; ++i)
	{
		RA3TurretAI *turret = i >= 0 ? RA3TurretAI::of( m_turretAI[i] ) : nullptr;
		RA3TargetRecord *chooser = i < 0 ? own : turret != nullptr ? turret->ra3TargetRecord() : nullptr;
		if (chooser == nullptr)
			continue;
		const Object *had = chooser->given( FALSE );
		if (victim != nullptr ? had == victim : had == nullptr && chooser->picked() == nullptr && !chooser->atPlace())
			continue;
		changed = TRUE;
		if (victim != nullptr)
			chooser->give( victim );
		else
			chooser->drop();
		if (turret != nullptr)
			turret->friend_notifyStateMachineChanged();
	}
	if (changed)
		wakeUpNow();
}

/// (6FC780) the dead have none. CSE_RA3_DEAD_VICTIM_OLD=1: they keep it, as before
Object *RA3AIUpdateInterface::getCurrentVictim() const
{
	if (getObject()->isEffectivelyDead() && asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_DEAD_VICTIM_OLD") ))
		return nullptr;
	if (RA3TargetRecord::on())
	{
		if (Object *target = ra3ChosenTarget())
			return target;
		if (ra3TargetRecord() != nullptr)
			return nullptr;
	}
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

/// asleep or not is all there is of an attitude (AI+258: 722700 writes -2, 722730 and 7AF220 write 0; 837E90, 755AF0 and 7D9F10
/// ask only for -2). The team's and the map's aggressiveness does not reach the unit, nor does its stance (7640F0). HOLD_FIRE
/// answers PASSIVE: it takes no target by itself (836840, 7FE520). CSE_RA3_ATTITUDE_OLD=1: Zero Hour's five moods, as before
AttitudeType RA3AIUpdateInterface::getAttitude() const
{
	if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_ATTITUDE_OLD") ))
		return m_ra3Asleep ? ATTITUDE_SLEEP : isHoldFireStance() ? ATTITUDE_PASSIVE : ATTITUDE_NORMAL;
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

/** the engine's question, by what a unit of Red Alert 3's has: its stance (HOLD_FIRE takes nothing by itself: 836840) and whether it sleeps (AI+600,
	-2). There are no moods (getAttitude). CSE_RA3_ATTITUDE_OLD=1, and Command & Conquer 3's games: ra3OldMoodAdjustment */
UnsignedInt RA3AIUpdateInterface::getMoodMatrixActionAdjustment( MoodMatrixAction action ) const
{
	const Object *me = getObject();
	const Player *player = me->getControllingPlayer();
	if (!asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_ATTITUDE_OLD") ) || !TheGlobalData->m_ra3Only || player == nullptr || getStateMachine() == nullptr)
		return ra3OldMoodAdjustment( action );
	// (a squad's member not shown on its own goes by its squad)
	if (me->isKindOf( KINDOF_INFANTRY ) && me->isKindOf( KINDOF_IGNORED_IN_GUI ))
		return MAA_Action_Ok;
	if (action == MM_Action_Idle)
		return MAA_Action_Ok | ( m_unitStance == UNIT_STANCE_HOLD_FIRE ? MAA_Affect_Range_IgnoreAll :
			m_unitStance == UNIT_STANCE_AGGRESSIVE ? MAA_Affect_Range_Aggressive : 0 );
	const Bool byComputer = player->getPlayerType() != PLAYER_HUMAN;
	if (byComputer && isAsleep())
		return MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll;
	return MAA_Action_Ok | ( byComputer && action == MM_Action_Move && isHoldFireStance() ? MAA_Affect_Range_WaitForAttack : 0 );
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
	// (7640F0, E1: 836840) HOLD_FIRE shuts its choosers but for an attack move, leaving it opens them
	const Int was = m_unitStance;
	m_unitStance = stance;
	if (was != stance && ( was == UNIT_STANCE_HOLD_FIRE || stance == UNIT_STANCE_HOLD_FIRE ))
		ra3OpenTargetRecords( stance != UNIT_STANCE_HOLD_FIRE, stance == UNIT_STANCE_HOLD_FIRE );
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
