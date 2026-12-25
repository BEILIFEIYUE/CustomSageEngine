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

// FILE: SageAIStates.cpp
// Desc: the later SAGE games' (Command & Conquer 3, Red Alert 3) versions of Generals' AI states; ZH's are in AIStates.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/SageGame.h"
#include "Common/LogicSwitch.h"
#include "Common/ActionManager.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/CRCDebug.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Module/RA3ModelConditionAudioLoopClientBehavior.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/RA3WeaponSounds.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/AIDock.h"
#include "GameLogic/AIGuard.h"
#include "GameLogic/AIGuardRetaliate.h"
#include "GameLogic/AITNGuard.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Squad.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/Weapon.h"
#include "Common/OpenCNCRules.h"	// OpenCNC (S3-2)
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3DeployStyleAIUpdate.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3HitReactionBehavior.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3PushGame.h"	// OpenCNC (rules 4, M3)
#include "GameLogic/RA3Mover.h"	// OpenCNC (rules 4, P0-4: test9, the arrival with the new mover)
#include "Common/PerfStats.h"	// OpenCNC (e14_s56) -perfReport's counts (reads only)
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "AIStatesInternal.h"


// State transition conditions ----------------------------------------------------------------------------
/**
 * Return true if the machine's owner's current weapon's range
 * cannot reach the goalObject.
 */
Bool outOfWeaponRangeObjectSage( State *thisState, void* userData )
{
	Object *obj = thisState->getMachineOwner();
	Object *victim = thisState->getMachineGoalObject();
	Weapon *weapon = obj->getCurrentWeapon();

	CRCDEBUG_LOG(("outOfWeaponRangeObject()"));
	// OpenCNC (IDA round 14, 14.2.1: 81C520, 759DF0): a FinishAttackOnceStarted weapon finishing what it began keeps the
	// unit at its aiming, the target out of range or not (and fires: the range is not asked meanwhile)
	if (weapon && RA3Weapon::orNone(weapon).ra3Finishing())
		return false;
	if (victim && weapon)
	{
		Bool viewBlocked = false;
		AIUpdateInterface *ai = obj->getAI();
		Bool onGround = true;
		if (ai) {
			onGround = ai->isDoingGroundMovement();
		}
		if( obj->isKindOf(KINDOF_IMMOBILE) ) {
			onGround = true;
		}
		// brutal special case for stinger soldiers, who
		// generally don't have locomotors, but are still on the ground.
		if (obj->isKindOf(KINDOF_SPAWNS_ARE_THE_WEAPONS))
		{
			onGround = true;
		}
		Object *containedBy = obj->getContainedBy();
		if( containedBy && (containedBy->isKindOf( KINDOF_STRUCTURE ) || !containedBy->isAirborneTarget()) )
		{
			//Contained objects on the ground -- garrisoned buildings for example!
			onGround = true;
		}
		// srj sez: at tiny ranges, isAttackViewBlockedByObstacle() can return false positives,
		// so just skip it for contact weapons
		if (victim && !weapon->isContactWeapon() && onGround && !victim->isSignificantlyAboveTerrain())
		{
			viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(obj, *obj->getPosition(), victim, *victim->getPosition());
		}
		// OpenCNC (Red Alert 3): GGC_RA3_ATTACK_DEBUG=<template>: why the target counts as out of range (only a log)
		static const char *watched = getenv("GGC_RA3_ATTACK_DEBUG");
		if (watched && obj->getTemplate()->getName() == watched && !weapon->hasLeechRange() &&
		    (viewBlocked || !weapon->isWithinAttackRange(obj, victim)))
			fprintf(stderr, "[ra3attack] frame %u %s %u: out of range of %u %s (%s; %.1f apart)\n", TheGameLogic->getFrame(), watched,
			        (unsigned)obj->getID(), (unsigned)victim->getID(), victim->getTemplate()->getName().str(),
			        viewBlocked ? "the view blocked" : "beyond its range",
			        sqrtf(ThePartitionManager->getDistanceSquared(obj, victim, FROM_BOUNDINGSPHERE_2D)));
		// A weapon with leech range temporarily has unlimited range and is locked onto its target.
		if (!weapon->hasLeechRange() && viewBlocked)
		{
			//CRCDEBUG_LOG(("outOfWeaponRangeObject() - object %d (%s) view is blocked for attacking %d (%s)",
			//	obj->getID(), obj->getTemplate()->getName().str(),
			//	victim->getID(), victim->getTemplate()->getName().str()));
			return true;
		}
		if (!weapon->hasLeechRange() && !weapon->isWithinAttackRange(obj, victim))
		{
			//CRCDEBUG_LOG(("outOfWeaponRangeObject() - object %d (%s) is out of range for attacking %d (%s)",
			//	obj->getID(), obj->getTemplate()->getName().str(),
			//	victim->getID(), victim->getTemplate()->getName().str()));
			return true;
		}
	}

	return false;
}
//----------------------------------------------------------------------------------------------
/**
 * Stake out our space.
 */
/// OpenCNC (rules 4, E131 2026-12-01, RI-8 / R44A-4 of claude_docs/r44_result_A.md 2 (b) / (d)): Red Alert 3's AIIdleState
/// draws (0, trunc(IdleTargetTime x 15)) on enter (7F0400 / 7F042F, E1), 0 s in all of 1.12's data (GOC-5), so no draw: t44s
/// E3, every one (0, 0). So Generals' idle draws none under rules 4 either (STAND-IN: the data not read, 0).
/// GGC_RA3_IDLE_ENTER_DRAW_OLD=1: the draw (0, 30) as before
static Bool ra3IdleEnterNoDraw()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_IDLE_ENTER_DRAW_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}


//----------------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, IDA round 16, 16.1.3: 817C90 / 8084B0): the moves (AIInternalMoveTo's enter and update) fail
	* while the object has Red Alert 3's status IMMOBILE (51) or IMMOBILE_ALLOW_ROTATE (52): a Tank Bounty Hunter in its
	* hole takes the order, keeps its toggle, and does not go (turning on the spot is not a move). Before, it took the
	* move and stood "moving" at 0% speed. GGC_RA3_IMMOBILE_MOVE_OLD=1: as before (only the engine's IMMOBILE) */
//----------------------------------------------------------------------------------------------------------
static Bool ra3MoveBlocked( const Object *obj )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_IMMOBILE_MOVE_OLD") && GGC_LOGIC_ENV("GGC_RA3_IMMOBILE_MOVE_OLD")[0] == '1';
	if (old || obj == nullptr || !TheGlobalData->m_ra3Only)
		return FALSE;
	static const Int immobile = RA3WeaponStatuses::statusIndex("IMMOBILE");
	static const Int allowRotate = RA3WeaponStatuses::statusIndex("IMMOBILE_ALLOW_ROTATE");
	return (immobile >= 0 && RA3WeaponStatuses::isOn(obj, immobile)) || (allowRotate >= 0 && RA3WeaponStatuses::isOn(obj, allowRotate));
}


//----------------------------------------------------------------------------------------------------------
/**
 * Compute a valid spot to fire our weapon from.
 * Result in m_goalPosition.
 * Return false if can't find a good spot.
 */
Bool AIAttackApproachTargetState::computePathSage()
{
	Bool forceRepath = false;

	// if we're immobile we can't possibly approach the target
	if( getMachineOwner()->isMobile() == false )
		return false;

	//CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - begin for object %d", getMachineOwner()->getID()));

	AIUpdateInterface *ai = getMachineOwner()->getAI();

	if (ai->isBlockedAndStuck())
	{
		forceRepath = true;
		// Intense logging. jba
		//CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - stuck, recomputing for object %d", getMachineOwner()->getID()));
	}
	if (m_waitingForPath) return true;

	if (!forceRepath && ai->getPath()==nullptr && !ai->isWaitingForPath())
	{
		forceRepath = true;
	}

	// OpenCNC (IDA round 14, 14.1.3: 7FDD10, 7FDC60): Red Alert 3's move to attack finds its way again when the target,
	// not IMMOBILE, has moved more than 0.4 of its distance from the attacker since the last time (squared: 0.16 of the
	// distance squared, strictly), whenever it is asked; not by a least time between. GGC_RA3_APPROACH_OLD=1: the
	// engine's (a tenth of the distance, MIN_RECOMPUTE_TIME apart)
	const Bool approachOld = GGC_LOGIC_ENV("GGC_RA3_APPROACH_OLD") && GGC_LOGIC_ENV("GGC_RA3_APPROACH_OLD")[0] == '1';
	const Bool ra3Repath = !approachOld && TheGlobalData->m_ra3Only && RA3StateMachine::usedFor(getMachineOwner()) &&
		getMachineGoalObject() != nullptr;

	// force minimum time between recomputation
	/// @todo Unify recomputation conditions & account for obj ID so everyone doesn't compute on the same frame (MSB)
	if (!forceRepath && !ra3Repath && TheGameLogic->getFrame() - m_approachTimestamp < MIN_RECOMPUTE_TIME)
	{
		//CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - bailing because of min time for object %d", getMachineOwner()->getID()));
		return true;
	}

	// OpenCNC (2026-11-02): "found again" only after this state's own first path (onEnter clears m_prevVictimPos; the
	// first request sets it). A path left from an earlier order (the AI's move to where a transport lets them out) was
	// taken for it, and against an IMMOBILE target no path was ever asked: the approach "arrived" at the old path's end,
	// the aim found the target out of range, the pursuit gave up, the approach again, every frame (aitransport: the
	// conscripts let out by an Allied refinery stood still for 500 frames). GGC_RA3_APPROACH_FIRST_OLD=1: as before
	const Bool firstOld = GGC_LOGIC_ENV("GGC_RA3_APPROACH_FIRST_OLD") && GGC_LOGIC_ENV("GGC_RA3_APPROACH_FIRST_OLD")[0] == '1';
	const Bool firstPath = !firstOld && m_prevVictimPos.x == 0.0f && m_prevVictimPos.y == 0.0f && m_prevVictimPos.z == 0.0f;

	// if we have a goal object, move to it, otherwise move to goal position
	if (getMachineGoalObject() && ra3Repath && !forceRepath && !firstPath)
	{
		const Object *victim = getMachineGoalObject();
		const Coord3D *at = victim->getPosition(), *from = getMachineOwner()->getPosition();
		const Real mx = at->x - m_prevVictimPos.x, my = at->y - m_prevVictimPos.y;
		const Real dx = at->x - from->x, dy = at->y - from->y;
		if (victim->isKindOf(KINDOF_IMMOBILE) || !(mx * mx + my * my > 0.16f * (dx * dx + dy * dy)))
			return true;
	}

	m_approachTimestamp = TheGameLogic->getFrame();

	// if we have a goal object, move to it, otherwise move to goal position
	if (getMachineGoalObject())
	{

		Object* source = getMachineOwner();
		// if our victim's position hasn't changed, don't re-path
		if (!forceRepath && !ra3Repath && isSamePosition(source->getPosition(), &m_prevVictimPos, getMachineGoalObject()->getPosition() ))
		{
			CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - bailing because victim in same place for object %d", getMachineOwner()->getID()));
			return true;
		}

		Weapon* weapon = source->getCurrentWeapon();
		if (!weapon)
		{
			CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - bailing because of no weapon for object %d", getMachineOwner()->getID()));
			return false;
		}

		// remember where we think our victim is, so if it moves, we can re-path
		Object *victim = getMachineGoalObject();
		m_prevVictimPos = *victim->getPosition();
		if (canPursue(source, weapon, victim))
		{
			return false;  // break out, and do the pursuit state.
		}
		setAdjustsDestination(true);
		if (weapon->isContactWeapon())
		{
			// Weapon is basically a contact weapon, so let the attacker pathfind into the target.
			ai->ignoreObstacle(victim);
			setAdjustsDestination(false); // We want to run into the target.
			ai->setPathExtraDistance(10*PATHFIND_CELL_SIZE_F); // We don't want it to slow down.
		}

		m_goalPosition = m_prevVictimPos;
		m_waitingForPath = true;

		Coord3D pos;
		victim->getGeometryInfo().getCenterPosition( *victim->getPosition(), pos );

		CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - requestAttackPath() for object %d", getMachineOwner()->getID()));
		ai->requestAttackPath(victim->getID(), &pos );
		m_stopIfInRange = false; // we have calculated a position to shoot from, so go there.

		CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - bailing after repathing for object %d", getMachineOwner()->getID()));
		return true;
	}
	else
	{
		// goal position.
		setAdjustsDestination(true);
		m_stopIfInRange = false; // Attack position is used by missiles, and they hit the position.
		m_goalPosition = *getMachineGoalPosition();
		if (!forceRepath)
		{
			CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - bailing because we're aiming for a fixed position for object %d", getMachineOwner()->getID()));
			return true; // fixed positions don't move.
		}
		// must use computeAttackPath so that min ranges are considered.
		m_waitingForPath = true;
		ai->requestAttackPath(INVALID_ID, &m_goalPosition);
		CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - bailing after repathing at a fixed position for object %d", getMachineOwner()->getID()));
		return true;
	}


	CRCDEBUG_LOG(("AIAttackApproachTargetState::computePath - bailing at end of function for object %d", getMachineOwner()->getID()));
	return true;
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, 2026-10-31): GGC_RA3_ATTACK_DEBUG=<template name>: where an attack of an object of that
	* template gives up (the line of the STATE_FAILURE); only a log */
//----------------------------------------------------------------------------------------------------------
static StateReturnType ra3AttackFail( const Object *obj, Int line )
{
	static const char *watched = getenv("GGC_RA3_ATTACK_DEBUG");
	if (watched && obj && obj->getTemplate()->getName() == watched)
		fprintf(stderr, "[ra3attack] frame %u %s %u: gives up at AIStates.cpp:%d\n", TheGameLogic->getFrame(),
		        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), line);
	return STATE_FAILURE;
}

/** (the same, where it is done with STATE_SUCCESS) */
static StateReturnType ra3AttackDone( const Object *obj, Int line )
{
	static const char *watched = getenv("GGC_RA3_ATTACK_DEBUG");
	if (watched && obj && obj->getTemplate()->getName() == watched)
		fprintf(stderr, "[ra3attack] frame %u %s %u: done at AIStates.cpp:%d\n", TheGameLogic->getFrame(),
		        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), line);
	return STATE_SUCCESS;
}

//----------------------------------------------------------------------------------------------------------
StateReturnType AIAttackApproachTargetState::onEnterSage()
{
	// contained by AIAttackState, so no separate timer
	// urg. hacky. if we are a projectile, turn on precise z-pos.
	//CRCDEBUG_LOG(("AIAttackApproachTargetState::onEnter() - object %d", getMachineOwner()->getID()));
	Object* source = getMachineOwner();
	AIUpdateInterface* ai = source->getAI();
	// OpenCNC (IDA round 14, 14.2.4: 7EE5B0) it leaves its aiming to move: a PER_TARGET weapon aims again after
	if (TheGlobalData->m_ra3Only)
	{
		if (RA3Weapon::ra3PreFirePerTargetSetOn())
			RA3WeaponSet::of(source).ra3LeftAimAll();
		else if (source->getCurrentWeapon())
			RA3Weapon::orNone(source->getCurrentWeapon()).ra3LeftAim();
	}
	if (source->isKindOf(KINDOF_PROJECTILE))
	{
		ai->setCurLocomotorUsePreciseZPos(true);
	}

	if (getMachine()->isGoalObjectDestroyed())
	{
		return ra3AttackDone(getMachineOwner(), __LINE__); // Already killed victim.
	}

	//If our object is deployed, can't tell him to move!
	//if( source && source->testStatus( OBJECT_STATUS_DEPLOYED ) )
//	{
//		return ra3AttackDone(getMachineOwner(), __LINE__);
//	}

	m_prevVictimPos.x = 0.0f;
	m_prevVictimPos.y = 0.0f;
	m_prevVictimPos.z = 0.0f;

	m_approachTimestamp = -MIN_RECOMPUTE_TIME;

	// See if we're close enough.
	Object *victim = getMachineGoalObject();
	if (victim)
	{
		Weapon* weapon = source->getCurrentWeapon();
		if (!weapon)
		{
			return ra3AttackFail(getMachineOwner(), __LINE__);
		}
		if (weapon->isWithinAttackRange(source, victim))
		{
			Bool viewBlocked = false;
			if (source && victim && ai->isDoingGroundMovement() && !victim->isSignificantlyAboveTerrain())
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), victim, *victim->getPosition());
			}
			if (!viewBlocked)
			{
				return ra3AttackDone(getMachineOwner(), __LINE__);
			}
		}

		// Check here:  If we are a player, and we got to this state via an ai command (ie we auto-acquired),
		// we don't want to chase the unit. isAllowedToChase is set when we are in a deploy and attack state (troop crawler).
		// Kris (July 2003): If we are retaliating... don't fail out!
		if( ai->getCurrentStateID() != AI_GUARD_RETALIATE )
		{
			if (source->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN)
			{
				if (ai->getLastCommandSource() == CMD_FROM_AI && !ai->isAllowedToChase() )
				{
					if (!weapon->isContactWeapon())
					{
						return ra3AttackFail(getMachineOwner(), __LINE__);
					}
				}
			} else {
				// Computer player.  Don't chase aircraft, unless we're hunting. jba [8/27/2003]
				Bool hunt = ai->getCurrentStateID() == AI_HUNT;
				if (!hunt && victim->isKindOf(KINDOF_AIRCRAFT) && victim->isAirborneTarget())
				{
					return ra3AttackFail(getMachineOwner(), __LINE__);
				}
			}
		}
		if (canPursue(source, weapon, victim))
		{
			return ra3AttackDone(getMachineOwner(), __LINE__);  // break out, and do the pursuit state.
		}
	} else {
		// Attacking a position.  For a variety of reasons, we need to destroy any existing path or we spin. jba. [8/25/2003]
		ai->destroyPath();
	}
	// If we have a turret, start aiming.
	WhichTurretType tur = ai->getWhichTurretForCurWeapon();
	if (tur != TURRET_INVALID)
	{
		if (m_isAttackingObject)
		{
			ai->setTurretTargetObject(tur, victim, m_isForceAttacking);
		}
		else
		{
			ai->setTurretTargetPosition(tur, getMachineGoalPosition());
		}
	}

	// find a good spot to shoot from
	//CRCDEBUG_LOG(("AIAttackApproachTargetState::onEnter() - calling computePath() for object %d", getMachineOwner()->getID()));
	if (computePath() == false)
		return ra3AttackFail(getMachineOwner(), __LINE__);

	setAdjustsDestination(false);
	StateReturnType ret =  AIInternalMoveToState::onEnter();
	setAdjustsDestination(true);
	return ret;
}

//----------------------------------------------------------------------------------------------------------
// OpenCNC (Red Alert 3, R6.10 (2)): an aircraft with wings (it cannot turn where it is) that circles for its attack
// (JetAIUpdate CirclesForAttack)
static Bool isRA3CirclingAttacker(const Object *obj)
{
	const AIUpdateInterface *ai = obj->getAI();
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI(ai);
	return jet && jet->friend_ra3CirclesForAttack() && ai->hasCurLocomotor() && ai->getCurLocomotorMinSpeed() > 0 &&
	       obj->isAboveTerrain();
}

/// OpenCNC (rules 4, E148 12-04; r45_result_B 3-(1) / (4), r46_result_B 2-(3) / (4): 7FB7E0 / 7FBA00 / 712EE0, BE704C = 0.3 E2) a HELD
/// shooter's aim tolerance is at least 0.3 rad: the riders of a garrison or transport whose passengers fire (the civilian
/// buildings, the Soviet bunker, the two Japanese transports: HELD from onContaining to onRemoving), a unit just out of its
/// factory (JustBuiltTime, GGC_RA3_JUSTBUILT_HELD_OLD). It fires sooner, it does not stop firing. GGC_RA3_HELD_AIMDELTA_OLD=1: as before
static Real ra3HeldAimDelta( const Object *source, Real aimDelta )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HELD_AIMDELTA_OLD");
	if( aimDelta < 0.3f && source != nullptr && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') &&
		source->isDisabledByType( DISABLED_HELD ) )
		return 0.3f;
	return aimDelta;
}

//----------------------------------------------------------------------------------------------------------
StateReturnType AIAttackApproachTargetState::updateInternalSage()
{
	AIUpdateInterface* ai = getMachineOwner()->getAI();
	//CRCDEBUG_LOG(("AIAttackApproachTargetState::updateInternal() - object %d", getMachineOwner()->getID()));
	if (getMachine()->isGoalObjectDestroyed())
	{
		ai->notifyVictimIsDead();
		ai->setCurrentVictim(nullptr);
		return ra3AttackFail(getMachineOwner(), __LINE__);
	}
	m_stopIfInRange = !ai->isAttackPath();

	StateReturnType code = STATE_FAILURE;
 	Object* source = getMachineOwner();
	Weapon* weapon = source->getCurrentWeapon();
	Object *victim = getMachineGoalObject();
	if (victim)
	{
 		if (source->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER)
		{
			Bool hunt = ai->getCurrentStateID() == AI_HUNT;
			// Computer player.  Don't chase aircraft unless hunting. jba [8/27/2003]
			if (!hunt && victim->isKindOf(KINDOF_AIRCRAFT) && victim->isAirborneTarget())
			{
				return ra3AttackFail(getMachineOwner(), __LINE__);
			}
		}
		if( victim->testStatus( OBJECT_STATUS_STEALTHED ) && !victim->testStatus( OBJECT_STATUS_DETECTED ) && !victim->testStatus( OBJECT_STATUS_DISGUISED ) )
		{
			// If obj is stealthed, can no longer approach.
			// TheSuperHackers @bugfix Stubbjax 19/11/2025 Except when disarming stealthed mines or traps.
#if RETAIL_COMPATIBLE_CRC
			return ra3AttackFail(getMachineOwner(), __LINE__);
#else
			const Bool isTargetingMine = weapon && weapon->getDamageType() == DAMAGE_DISARM &&
				(victim->isKindOf(KINDOF_MINE) || victim->isKindOf(KINDOF_BOOBY_TRAP) || victim->isKindOf(KINDOF_DEMOTRAP));

			if (!isTargetingMine)
				return ra3AttackFail(getMachineOwner(), __LINE__);
#endif
		}
		ai->setCurrentVictim(victim);
		// Attacking an object.
		if (weapon && weapon->isContactWeapon() && weapon->isWithinAttackRange(source, victim))
		{
			return ra3AttackDone(getMachineOwner(), __LINE__);
		}
		// OpenCNC (Red Alert 3, R6.10 (2)): an aircraft that circles for its attack fires as it passes (in range and aimed),
		// without going on to where its path ends
		if (TheGlobalData->m_ra3Only && weapon && isRA3CirclingAttacker(source) && weapon->isWithinAttackRange(source, victim) &&
		    fabs(ThePartitionManager->getRelativeAngle2D(source, victim)) < ra3HeldAimDelta(source, max(weapon->getAimDelta(), 0.035f)))
		{
			return ra3AttackDone(getMachineOwner(), __LINE__);
		}
		if (m_stopIfInRange && weapon && weapon->isWithinAttackRange(source, victim))
		{
			Bool viewBlocked = false;
			if (victim && ai->isDoingGroundMovement() && !victim->isSignificantlyAboveTerrain())
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), victim, *victim->getPosition());
			}
			if (!viewBlocked)
			{
				return ra3AttackDone(getMachineOwner(), __LINE__);
			}
		}
		// find a good spot to shoot from
		//CRCDEBUG_LOG(("AIAttackApproachTargetState::updateInternal() - calling computePath() to victim for object %d", getMachineOwner()->getID()));
		if (computePath() == false)
			return ra3AttackDone(getMachineOwner(), __LINE__);
		code = AIInternalMoveToState::update();


		if (code != STATE_CONTINUE)
		{
			return ra3AttackDone(getMachineOwner(), __LINE__);	// Always return state success, as state failure exits the attack.
			// we may need to aim & do another approach if the target moved.  jba.
		}
	}
	else
	{
		// Attacking a position.
		// find a good spot to shoot from
		//CRCDEBUG_LOG(("AIAttackApproachTargetState::updateInternal() - calling computePath() to position for object %d", getMachineOwner()->getID()));
		if (m_stopIfInRange && weapon && weapon->isWithinAttackRange(source, &m_goalPosition))
		{
			Bool viewBlocked = false;
			if ( ai->isDoingGroundMovement() )
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), nullptr, m_goalPosition);
			}
			if (!viewBlocked)
			{
				return ra3AttackDone(getMachineOwner(), __LINE__);
			}
		}
		if (computePath() == false)
			return ra3AttackFail(getMachineOwner(), __LINE__);
		code = AIInternalMoveToState::update();
	}
	return code;
}

//----------------------------------------------------------------------------------------------------------
void AIAttackApproachTargetState::onExitSage( StateExitType status )
{
	// contained by AIAttackState, so no separate timer
	AIInternalMoveToState::onExit( status );
	// OpenCNC (rules 4, R40D-6) the attack's approach stands for the original's state 1 (7F6D30, E1): no path kept without
	// status 157 (RA3AIUpdateInterface::ra3MoveEndAs7F6D30)
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(getMachineOwner()))
		ra3Ai->ra3MoveEndAs7F6D30();

	AIUpdateInterface *ai = getMachineOwner()->getAI();
	Object *obj = getMachineOwner();
	if (ai) {
		ai->ignoreObstacle(nullptr);

		// Per JohnA, this state should not be calling ai->destroyPath, because we can have spastic users
		// that click the target repeatedly. This will prevent the unit from stuttering for said spastic
		// users.
		// ai->destroyPath();
		// urg. hacky. if we are a projectile, reset precise z-pos.
		if (getMachineOwner()->isKindOf(KINDOF_PROJECTILE))
		{
			if (ai)
				ai->setCurLocomotorUsePreciseZPos(false);
		}
		if (ai->isDoingGroundMovement()) {
			Real dx = m_goalPosition.x-obj->getPosition()->x;
			Real dy = m_goalPosition.y-obj->getPosition()->y;
			if (dx*dx+dy*dy<PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F*0.125)
			{
				// We are doing accurate ground movement, so make sure we end exactly at the goal.
				obj->setPosition(&m_goalPosition);
			}
		}
	}

	m_isInitialApproach = false;	// We only want to allow turreted things to fire at enemies during their
																// first approach
}

//----------------------------------------------------------------------------------------------------------
StateReturnType AIAttackPursueTargetState::onEnterSage()
{
	// contained by AIAttackState, so no separate timer
	// If we return STATE_SUCCESS or STATE_FAILURE, we proceed to AIAttackApproachTargetState.
	Object* source = getMachineOwner();
	AIUpdateInterface* ai = source->getAI();
	// OpenCNC (IDA round 14, 14.2.4: 7EE5B0) it leaves its aiming to move: a PER_TARGET weapon aims again after
	if (TheGlobalData->m_ra3Only)
	{
		if (RA3Weapon::ra3PreFirePerTargetSetOn())
			RA3WeaponSet::of(source).ra3LeftAimAll();
		else if (source->getCurrentWeapon())
			RA3Weapon::orNone(source->getCurrentWeapon()).ra3LeftAim();
	}

	if (source->isKindOf(KINDOF_PROJECTILE))
	{
		//CRCDEBUG_LOG(("AIAttackPursueTargetState::onEnter() - is a projectile for object %d (%s)", getMachineOwner()->getID(), getMachineOwner()->getTemplate()->getName().str()));
		return ra3AttackDone(getMachineOwner(), __LINE__);	 // Projectiles go directly to AIAttackApproachTargetState.
	}

	if (getMachine()->isGoalObjectDestroyed())
	{
		//CRCDEBUG_LOG(("AIAttackPursueTargetState::onEnter() - goal object is destroyed for object %d (%s)", getMachineOwner()->getID(), getMachineOwner()->getTemplate()->getName().str()));
		return ra3AttackDone(getMachineOwner(), __LINE__); // Already killed victim.
	}
	if (!m_isAttackingObject)	{
		//CRCDEBUG_LOG(("AIAttackPursueTargetState::onEnter() - not attacking for object %d (%s)", getMachineOwner()->getID(), getMachineOwner()->getTemplate()->getName().str()));
		return ra3AttackDone(getMachineOwner(), __LINE__); // only pursue objects - positions don't move.
	}

	setAdjustsDestination(false);

	// Check here:  If we are a player, and we got to this state via an ai command (ie we auto-acquired),
	// we don't want to chase the unit.
	// Kris (July 2003): If we are retaliating... don't succeed out!
	// (OpenCNC, Red Alert 3: unless it may chase: the AGGRESSIVE stance, AIUpdateInterface::setRA3Stance)
	if( ai->getCurrentStateID() != AI_GUARD_RETALIATE )
	{
		if (source->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN)
		{
			if (ai->getLastCommandSource() == CMD_FROM_AI && !(TheGlobalData->m_ra3Only && ai->isAllowedToChase()))
			{
				return ra3AttackDone(getMachineOwner(), __LINE__);

			}
		}
	}

	m_prevVictimPos.x = 0.0f;
	m_prevVictimPos.y = 0.0f;
	m_prevVictimPos.z = 0.0f;

	m_approachTimestamp = -MIN_RECOMPUTE_TIME;

	// See if we're close enough.
	Object *victim = getMachineGoalObject();
	if (victim) {
		Weapon* weapon = source->getCurrentWeapon();
		if (!weapon)
		{
			return ra3AttackFail(getMachineOwner(), __LINE__);
		}
		if (!canPursue(source, weapon, victim) )
		{
			//CRCDEBUG_LOG(("AIAttackPursueTargetState::onEnter() - can't pursue for object %d (%s)", getMachineOwner()->getID(), getMachineOwner()->getTemplate()->getName().str()));
			return ra3AttackDone(getMachineOwner(), __LINE__);
		}
	}	else {
		//CRCDEBUG_LOG(("AIAttackPursueTargetState::onEnter() - no victim for object %d (%s)", getMachineOwner()->getID(), getMachineOwner()->getTemplate()->getName().str()));
		return ra3AttackDone(getMachineOwner(), __LINE__); // gotta have a victim.
	}
	// If we have a turret, start aiming.
	WhichTurretType tur = ai->getWhichTurretForCurWeapon();
	if (tur != TURRET_INVALID)
	{
		ai->setTurretTargetObject(tur, victim, m_isForceAttacking);
	} else {
		//CRCDEBUG_LOG(("AIAttackPursueTargetState::onEnter() - no turret for object %d (%s)", getMachineOwner()->getID(), getMachineOwner()->getTemplate()->getName().str()));
		return ra3AttackDone(getMachineOwner(), __LINE__); // we only pursue with turrets, as non-turreted weapons can't fire on the run.
	}

	// find a good spot to shoot from
	if (computePath() == false)
		return ra3AttackDone(getMachineOwner(), __LINE__);

	return AIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
void AIAttackPursueTargetState::onExitSage( StateExitType status )
{
	// contained by AIAttackState, so no separate timer
	//CRCDEBUG_LOG(("AIAttackPursueTargetState::onExit() for object %d (%s)", getMachineOwner()->getID(), getMachineOwner()->getTemplate()->getName().str()));
	AIInternalMoveToState::onExit( status );
	// OpenCNC (rules 4, R40D-6) the attack's approach stands for the original's state 1 (7F6D30, E1): no path kept without
	// status 157 (RA3AIUpdateInterface::ra3MoveEndAs7F6D30)
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(getMachineOwner()))
		ra3Ai->ra3MoveEndAs7F6D30();

	m_isInitialApproach = false;	// We only want to allow turreted things to fire at enemies during their
																// first approach
}

//----------------------------------------------------------------------------------------------------------
StateReturnType AIAttackAimAtTargetState::onEnterSage()
{
	// OpenCNC (rules 4, LC-3; STAND-IN) Generals' aim, where rules 4 runs Generals' attack machine (in the stand-in states:
	// AI_GUARD_RETALIATE, AI_GUARD, AI_HUNT ...), as the original's aim states (RA3AimFireState, 7EE570): the set kept,
	// ATTACKING taken, given back at the exit. This machine leaves the aim at each shot (its FIRE_WEAPON), so the set goes
	// back and is taken again each shot here; not saved. GGC_RA3_ATTACKSET_AIM_OLD=1: none
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(getMachineOwner()))
		m_keptLocomotorSet = ra3Ai->ra3AimEnterSet();
	// contained by AIAttackState, so no separate timer
	Object* source = getMachineOwner();
	Weapon* weapon = source->getCurrentWeapon();
	Object* victim = getMachineGoalObject();
	const Coord3D* targetPos = getMachineGoalPosition();
	AIUpdateInterface* sourceAI = source->getAI();
	AIUpdateInterface* victimAI = victim ? victim->getAI() : nullptr;

	m_canTurnInPlace = sourceAI->hasCurLocomotor() ? sourceAI->getCurLocomotorMinSpeed() == 0.0f : false;


//	if (!victim)
//		return STATE_CONTINUE; // Just continue till we get a victim.
// Ick.  This was originally a safety to a single line that required victim, and was never meant
// as an early return to all cases.  We now want to use preattack frames on ground position targets

	Bool inFiringRange = FALSE;

	//If the object is garrisoning a building, then we want to force the object
	//to move to the best fire point, check if it's in firing range, and if not
	//move it back so another unit with longer range can!
	Object *containedBy = source->getContainedBy();
	ContainModuleInterface *contain = containedBy ? containedBy->getContain() : nullptr;

	if( containedBy && weapon && contain && contain->isEnclosingContainerFor( source ) )
	{
		// non enclosing garrison containers do not use firepoints. Lorenzen, 6/11/03
		if (victim)
		{
			inFiringRange = contain->attemptBestFirePointPosition( source, weapon, victim );
		}
		else
		{
			inFiringRange = contain->attemptBestFirePointPosition( source, weapon, targetPos );
		}
	}
	else if( victim && weapon )
		inFiringRange = weapon->isWithinAttackRange( source, victim );
	else if( weapon )
		inFiringRange = weapon->isWithinAttackRange( source, targetPos );//See, I can be attacking the ground.  Perfectly valid.
	else
		return ra3AttackFail(getMachineOwner(), __LINE__); // can't happen.

	// add ourself as a targeter BEFORE calling isTemporarilyPreventingAimSuccess().
	if (victimAI)
		victimAI->addTargeter(source->getID(), true);

	if( sourceAI->areTurretsLinked() )
	{
		//Order all turrets to attack.
		for( Int i = 0; i < MAX_TURRETS; i++ )
		{
			if( m_isAttackingObject )
			{
				sourceAI->setTurretTargetObject( (WhichTurretType)i, victim, m_isForceAttacking );
			}
			else
			{
				sourceAI->setTurretTargetPosition( (WhichTurretType)i, getMachineGoalPosition() );
			}
		}
	}
	else
	{
		WhichTurretType tur = sourceAI->getWhichTurretForCurWeapon();
		if (tur != TURRET_INVALID)
		{
			//Order specific turret to attack.
			if (m_isAttackingObject)
			{
				sourceAI->setTurretTargetObject(tur, victim, m_isForceAttacking);
			}
			else
			{
				sourceAI->setTurretTargetPosition(tur, getMachineGoalPosition());
			}
		}
		else
		{
			// GS moved contact weapon check in here, because Success can never be given to a unit in this state
			// using a turret to attack.  Check out ::update and you will see.

			Bool preventing = victimAI && victimAI->isTemporarilyPreventingAimSuccess();

			// Contact weapons don't aim.  They just go boom.  jba.
			if( weapon && weapon->isContactWeapon() && inFiringRange && !preventing )
				return ra3AttackDone(getMachineOwner(), __LINE__);
		}
	}
	m_setLocomotor = false;

	source->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_AIMING_WEAPON ) );
	return STATE_CONTINUE;
}

namespace RA3LosShot { Bool blocks( const Object *obj, const Object *victim, const Weapon *weapon ); }	// OpenCNC (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT): RA3FsmTable.cpp

//----------------------------------------------------------------------------------------------------------
/**
 * Orient the machine's owner to face towards the given target
 */

StateReturnType AIAttackAimAtTargetState::updateSage()
{
	// contained by AIAttackState, so no separate timer
	Object* source = getMachineOwner();
	AIUpdateInterface* sourceAI = source->getAI();

	if (!source->hasAnyWeapon())
		return ra3AttackFail(getMachineOwner(), __LINE__);

	Object* victim = getMachineGoalObject();
	if (m_isAttackingObject)
	{
		// (OpenCNC, IDA round 14, 14.2.1: 2040 -> Busy, 7F25B0) a dying target: a FinishAttackOnceStarted weapon finishing
		// what it began is waited for, then the attack ends
		if (victim && victim->isEffectivelyDead() && source->getCurrentWeapon() && RA3Weapon::orNone(source->getCurrentWeapon()).ra3Finishing())
			return STATE_CONTINUE;
		if (!victim || victim->isEffectivelyDead())
			return ra3AttackFail(getMachineOwner(), __LINE__);	// can't aim at dead things
	}

	WhichTurretType tur = sourceAI->getWhichTurretForCurWeapon();
	if (tur != TURRET_INVALID)
	{
		if (m_isAttackingObject)
		{
			sourceAI->setTurretTargetObject(tur, victim, m_isForceAttacking);
		}
		else
		{
			sourceAI->setTurretTargetPosition(tur, getMachineGoalPosition());
		}
		// if we have a turret, but it is incapable of turning, turn ourself.
		// (gotta do this for units like the Comanche, which have fake "turrets"
		// solely to allow for attacking-on-the-move...)
		if (sourceAI->getTurretTurnRate(tur) != 0.0f)
		{
			// The Body can never return Success if the weapon is on the turret, or else we end
			// up shooting the current weapon (which is on the turret) in the wrong direction.
			// We always say Continue, so the Turret can do its own Aiming state.
//			if (m_isAttackingObject && source->canCrushOrSquish(victim)) {
//				return ra3AttackDone(getMachineOwner(), __LINE__);
//			}
			// OpenCNC (S3-2, IDA round 13 §13.6.1: 8018A0, 7F4650, 7F4780): Red Alert 3's AimFireAtObject turns the body
			// towards the target as well, a whole-turn turret too: beyond max(AcceptableAimDelta, 0.035 rad) when it can
			// turn in place; within it the turn it asked for is dropped. GGC_RA3_FSM_BODYAIM_OLD=1: the body stays
			if (ra3BodyAims(source) && m_canTurnInPlace)
			{
				const Real relAngle = m_isAttackingObject ? ThePartitionManager->getRelativeAngle2D( source, victim ) :
				                                            ThePartitionManager->getRelativeAngle2D( source, getMachineGoalPosition() );
				const Weapon *weapon = source->getCurrentWeapon();
				Real aimDelta = weapon ? weapon->getAimDelta() : 0.0f;
				if (aimDelta < 0.035f)
					aimDelta = 0.035f;
				aimDelta = ra3HeldAimDelta(source, aimDelta);   // (rules 4, E148 12-04, HELD)
				if (fabs(relAngle) > aimDelta)
				{
					sourceAI->setLocomotorGoalOrientation(source->getOrientation() + relAngle);
					m_setLocomotor = true;
				}
				else if (m_setLocomotor)
				{
					sourceAI->setLocomotorGoalNone();
					m_setLocomotor = false;
				}
			}
			return STATE_CONTINUE;
		}

		// else fall thru!
	}

	// no else here!
	{
		Real relAngle = m_isAttackingObject ?
											ThePartitionManager->getRelativeAngle2D( source, victim ) :
											ThePartitionManager->getRelativeAngle2D( source, getMachineGoalPosition() );

		const Real REL_THRESH = 0.035f;	// about 2 degrees. (getRelativeAngle2D is current only accurate to about 1.25 degrees)

		Weapon* weapon = source->getCurrentWeapon();
		Real aimDelta = weapon ? weapon->getAimDelta() : 0.0f;

		if (aimDelta < REL_THRESH)
		{
			aimDelta = REL_THRESH;
		}
		aimDelta = ra3HeldAimDelta(source, aimDelta);   // (rules 4, E148 12-04, HELD)

		//DEBUG_LOG(("AIM: desired %f, actual %f, delta %f, aimDelta %f, goalpos %f %f",rad2deg(obj->getOrientation() + relAngle),rad2deg(obj->getOrientation()),rad2deg(relAngle),rad2deg(aimDelta),victim->getPosition()->x,victim->getPosition()->y));
		if (m_canTurnInPlace)
		{
			if (fabs(relAngle) > aimDelta)
			{
				Real desiredAngle = source->getOrientation() + relAngle;
				sourceAI->setLocomotorGoalOrientation(desiredAngle);
				m_setLocomotor = true;
			}
		}
		else
		{
			Coord3D goal = m_isAttackingObject ? *victim->getPosition() : *getMachineGoalPosition();
			// OpenCNC (Red Alert 3, R6.10 (2)): an aircraft that circles for its attack (JetAIUpdate CirclesForAttack: the
			// Hammer tank's leeched drone) that cannot aim at its target flies on, and comes round again for another pass.
			// (test10, D1) The original's drone flies on over its target only as long as it could not turn onto it: 0-50 straight
			// on past it, then round at its least turning radius, never more than about 160 from it (not 4 turning radii out,
			// as we had it). So: straight on while the target is inside the circle of its tightest turn toward it (there it
			// would only circle round it), else at the target (its locomotor turns it round).
			// GGC_RA3_CIRCLES_OLD=1: within twice its turning radius of the target, 4 turning radii on, as before
			if (TheGlobalData->m_ra3Only && fabs(relAngle) >= aimDelta && isRA3CirclingAttacker(source))
			{
				const Bool circlesOld = GGC_LOGIC_ENV("GGC_RA3_CIRCLES_OLD") && GGC_LOGIC_ENV("GGC_RA3_CIRCLES_OLD")[0] == '1';
				Real turn = sourceAI->calcCurLocomotorMinTurnRadius(source->getBodyModule()->getDamageState(), nullptr);
				// (round 17, 17.3.2.1) a Red Alert 3 winged one's tightest turn: its turning radius (RA3Locomotor::
				// ra3WingsTurnRadius; the Vampire tank's drone's 75, not its TurnRate's 48)
				const RA3AIUpdateInterface *ra3SourceAI = RA3AIUpdateInterface::fromAI(sourceAI);
				const Real wingsTurn = (ra3SourceAI && ra3SourceAI->getRA3CurLocomotor())
					? ra3SourceAI->getRA3CurLocomotor()->ra3WingsTurnRadius(source,
						source->getPhysics() ? source->getPhysics()->getForwardSpeed2D() : 0.0f)
					: 0.0f;
				if (!circlesOld && wingsTurn > turn)
					turn = wingsTurn;
				const Coord3D *pos = source->getPosition();
				const Coord3D *dir = source->getUnitDirectionVector2D();
				const Real dx = goal.x - pos->x;
				const Real dy = goal.y - pos->y;
				if (circlesOld)
				{
					if (turn > 0 && dx * dx + dy * dy < sqr(2 * turn))
					{
						goal = *pos;
						goal.x += dir->x * 4 * turn;
						goal.y += dir->y * 4 * turn;
					}
				}
				else if (turn > 0)
				{
					// (the centre of its tightest turn to the side the target is on)
					const Real side = (dir->x * dy - dir->y * dx) >= 0 ? 1.0f : -1.0f;
					const Real cx = pos->x - dir->y * side * turn;
					const Real cy = pos->y + dir->x * side * turn;
					if (sqr(goal.x - cx) + sqr(goal.y - cy) < sqr(1.1f * turn))
					{
						goal = *pos;
						goal.x += dir->x * 2 * turn;
						goal.y += dir->y * 2 * turn;
					}
				}
			}
			sourceAI->setLocomotorGoalPositionExplicit(goal);
		}

		if (fabs(relAngle) < aimDelta /*&& !m_preAttackFrames*/ )
		{
			AIUpdateInterface* victimAI = victim ? victim->getAI() : nullptr;
			// add ourself as a targeter BEFORE calling isTemporarilyPreventingAimSuccess().
			// we do this every time thru, just in case we get into a squabble with our turret-ai
			// over whether or not we are a targeter... (srj)
			if (victimAI)
				victimAI->addTargeter(source->getID(), true);
			Bool preventing = victimAI && victimAI->isTemporarilyPreventingAimSuccess();
			if (preventing)
			{
				return STATE_CONTINUE;
			}
			// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-1) moving without CanFireWhileMoving / MeleeWeapon: no
			// request (Weapon::ra3MoveGateBlocks), it keeps aiming
			else if (ra3WeaponPermit(source) && source->getCurrentWeapon() && RA3Weapon::orNone(source->getCurrentWeapon()).ra3MoveGateBlocks(source))
			{
				return STATE_CONTINUE;
			}
			// OpenCNC (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT: R47A-9 759DF0 -> 6DD370, E1 + E2) an object target's view blocked: no
			// request, it keeps aiming (RA3LosShot::blocks). GGC_RA3_UNIT_LOS_SHOT_OLD=1: as before
			else if (ra3WeaponPermit(source) && m_isAttackingObject && RA3LosShot::blocks(source, victim, source->getCurrentWeapon()))
			{
				return STATE_CONTINUE;
			}
			// OpenCNC (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC: 759DFA, E2; R48T-14, E3) a weapon left without its target by the notify
			// tail: no request, no permit (Weapon::ra3TargetLost). GGC_RA3_WEAPON_TARGETSYNC_OLD=1: never lost
			else if (ra3WeaponPermit(source) && source->getCurrentWeapon() && RA3Weapon::orNone(source->getCurrentWeapon()).ra3TargetLost())
			{
				return STATE_CONTINUE;
			}
			// OpenCNC (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME: R48A-20 78B5F0, E1; R48T-16, E3) an interleaved slot's weapon in
			// its Reload: no request, no permit (Weapon::ra3InterleaveHolds). GGC_RA3_INTERLEAVE_NEXTFRAME_OLD=1: as before
			else if (ra3WeaponPermit(source) && source->getCurrentWeapon() && RA3Weapon::orNone(source->getCurrentWeapon()).ra3InterleaveHolds(source))
			{
				return STATE_CONTINUE;
			}
			// OpenCNC (S3-2): Red Alert 3: let fire (a frame ahead); it keeps aiming while the weapon reloads
			else if (ra3WeaponPermit(source) && RA3AIUpdateInterface::fromAI(sourceAI) != nullptr &&
			         !ra3AimPermits(source->getCurrentWeapon(), RA3AIUpdateInterface::fromAI(sourceAI)->ra3AimPermitFrame(), RA3AIUpdateInterface::fromAI(sourceAI)->ra3AimFireOnEntry()))
			{
				return STATE_CONTINUE;
			}
			else
			{
				return ra3AttackDone(getMachineOwner(), __LINE__);
			}
		}
	}

	if (source->isDisabledByType(DISABLED_HELD))
	{
		// We are contained by something (transport, building). This means we can't
		// actually move to the location and if we are firing on a specific target
		// and that target is no longer in range, then we need to abort the state
		// so it can fire on other targets.

		// Are we still in range?
		Weapon *weapon = source->getCurrentWeapon();

		// NO BAD WRONG!!! How can this be the one spot to convert an Object to a center pos?  We have
		// an attack object check for a reason!  The center and the edge can be very far apart.
//		const Coord3D *pos = m_isAttackingObject ? victim->getPosition() : getMachineGoalPosition();

		Bool inRange = FALSE;
		if( m_isAttackingObject )
			inRange = weapon ? weapon->isWithinAttackRange(source, victim) : FALSE;
		else
			inRange = weapon ? weapon->isWithinAttackRange(source, getMachineGoalPosition()) : FALSE;

		if( !weapon || !inRange )
		{
			// We're no longer in range, so exit with failure so we can automatically
			// reacquire a closer target if possible.
			return ra3AttackFail(getMachineOwner(), __LINE__);
		}
	}

	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
void AIAttackAimAtTargetState::onExitSage( StateExitType status )
{
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(getMachineOwner()))
		ra3Ai->ra3AimExitSet(m_keptLocomotorSet);
	m_keptLocomotorSet = (Int)LOCOMOTORSET_INVALID;
	// contained by AIAttackState, so no separate timer
	if (m_canTurnInPlace)
	{
		AIUpdateInterface* sourceAI = getMachineOwner()->getAI();
		// Tell the ai we are done moving, if we set the locomotor goal.
		if (sourceAI && m_setLocomotor)
			sourceAI->setLocomotorGoalNone();
	}
	else
	{
		// don't do the loco call, or else we will "wiggle"... we already have an appropriate goal
	}

	getMachineOwner()->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_AIMING_WEAPON ) );

	//getMachineOwner()->clearModelConditionState( MODELCONDITION_PREATTACK );
}

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
/**
 * Start firing.
 */
//----------------------------------------------------------------------------------------------------------
/** OpenCNC (S3-2, IDA round 11 §11.5): Red Alert 3's weapon slot lets a weapon fire a frame ahead
	(NotifyWeaponFiredInterface::firesOnEntry); GGC_RA3_FSM_PERMIT_OLD=1: as Generals */
//----------------------------------------------------------------------------------------------------------
Bool ra3WeaponPermit(const Object *obj)
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_FSM_PERMIT_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_FSM_PERMIT_OLD")[0] == '1';
	return !old && obj && OpenCNCRules::ruleSetOf(obj) == OpenCNCRules::RULESET_RA3;
}

Bool ra3BodyAims(const Object *obj)
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_FSM_BODYAIM_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_FSM_BODYAIM_OLD")[0] == '1';
	return !old && obj && OpenCNCRules::ruleSetOf(obj) == OpenCNCRules::RULESET_RA3;
}

Bool ra3AimPermits(const Weapon *weapon, UnsignedInt &permitFrame, Bool &fireOnEntry)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool before = permitFrame != 0 && permitFrame + 1 == now;
	permitFrame = now;
	// (rules 4, round 24 D 24.7 (a)) aimed and in range: the weapon's request this frame, in any of its states
	if (weapon)
		RA3Weapon::orNone(weapon).ra3NoteRequest();
	if (weapon && (weapon->getStatus() == BETWEEN_FIRING_SHOTS || weapon->getStatus() == RELOADING_CLIP))
		return FALSE;
	fireOnEntry = before;
	return TRUE;
}

Bool AIAttackState::firesOnEntry()
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(getMachineOwner());
	if (!ai)
		return FALSE;
	const Bool fire = ai->ra3AimFireOnEntry();
	ai->ra3AimFireOnEntry() = FALSE;
	return fire;
}

void AIAttackState::notePermitted()
{
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(getMachineOwner()))
		ai->ra3AimPermitFrame() = TheGameLogic->getFrame();
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E221 12-12, the third cycle's 10'-a PREFIRE_ABORT: R50D-60, 7AD3C0 = 838150 then 7AD200, the turret slot asks 759DF0's
	gates each frame as the body slot, E2 + E1; R49B-11, 6F9100: no latch, the PreFire ends) the request during this state's PreFire (the
	turret's FIRE, a neutral attack's): the view to an object (losShotBlocks: it marks the PreFire with LOS_PREFIRE_CANCEL), not moving
	(the move gate), not lost, in range (unless finishing: 6FED50); then noted (ra3NoteRequest), else none: the PreFire ends at the next
	weapon step (Weapon::ra3PreFireStep). STAND-IN: no aim test (the turret stays aimed in its FIRE). GGC_RA3_PREFIRE_ABORT_OLD=1: none
	noted, as before (the view still asked with LOS_PREFIRE_CANCEL) */
//----------------------------------------------------------------------------------------------------------
static void ra3PreFireRequest( Object *obj, Weapon *weapon, Object *victim, const Coord3D *pos )
{
	if ( !TheGlobalData->m_ra3Only || weapon == nullptr || !RA3WeaponTemplate::of(weapon->getTemplate()).hasRA3Times() || !ra3WeaponPermit( obj ) )
		return;
	const Bool abortOn = RA3Weapon::ra3PreFireAbortOn();
	if ( !abortOn && !RA3Weapon::ra3LosPreFireCancelOn() )
		return;
	const Bool blocked = victim != nullptr && RA3LosShot::blocks( obj, victim, weapon );
	if ( !abortOn || blocked || RA3Weapon::orNone(weapon).ra3MoveGateBlocks( obj ) || RA3Weapon::orNone(weapon).ra3TargetLost() )
		return;
	if ( !RA3Weapon::orNone(weapon).ra3Finishing() &&
		( victim != nullptr ? !weapon->isWithinAttackRange( obj, victim ) : ( pos == nullptr || !weapon->isWithinAttackRange( obj, pos ) ) ) )
		return;
	RA3Weapon::orNone(weapon).ra3NoteRequest();
}

/** OpenCNC (rules 4, E251 12-14, the fourth cycle's no. 1 AI_FIRE14: R51-08 = R51B-26, r51_result_B 4: IS_FIRING_WEAPON (14) is put on only
	by the weapon's PreFire enter (727740, with a PreFire time) and Fire enter (7AD5FF), taken off by their exits (7424E3 / 75A4D6), E2;
	the Generals AI attack states that put it on / take it off (7FBC90 ...) only in mode 0's machine, never Red Alert 3's units', E2 + E3:
	t26 0 calls) a Red Alert 3 game of rules 4: this state and AIAttackState neither put 14 on nor take it off (ours the weapon's:
	RA3AIUpdateInterface::ra3NoteFiring, 10D). GGC_RA3_AI_FIRE14_OLD=1: on at the enter, off at the exits, as before */
static Bool ra3AiFire14On()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_FIRE14_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}


//----------------------------------------------------------------------------------------------------------
/// OpenCNC (multi-game 1.3.7): a Command & Conquer 3 squad's member dead under an attack: the member of its squad nearest
/// the attacker (who attacks a squad's member attacks the squad: on to the next until the squad is gone); nullptr when
/// there is none left, or the attacker is a squad or a squad's member (a squad does its fighting through its members, and
/// they get their targets from it, CC3HordeContain)
static Object *nextSquadMember(const Object *source, const Object *dead)
{
	if (!TheGlobalData->m_ra3Only || dead == nullptr || CC3HordeContain::of(source) != nullptr
		|| CC3HordeMemberUpdate::of(source) != nullptr)
		return nullptr;
	const Object *squad = CC3HordeMemberUpdate::squadOf(dead);
	const CC3HordeContain *horde = squad ? CC3HordeContain::of(squad) : nullptr;
	return horde ? horde->getNearestMember(source) : nullptr;
}

//----------------------------------------------------------------------------------------------------------
/**
 * Execute one frame of "attack enemy" behavior.
 */

StateReturnType AIAttackState::updateSage()
{
	USE_PERF_TIMER(AIAttackState)
	// if we've met the conditions specified by m_attackParameters, we consider ourselves "successful."
	if (m_attackParameters && m_attackParameters->shouldExit(getMachine()))
	{
		return ra3AttackDone(getMachineOwner(), __LINE__);
	}

	Object* source = getMachineOwner();

	// if all of our weapons are out of ammo, can't attack.
	// (this can happen for units which never auto-reload, like the Raptor)
	if (source->isOutOfAmmo() && !source->isKindOf(KINDOF_PROJECTILE))
	{
		return ra3AttackFail(getMachineOwner(), __LINE__);
	}

	if (m_isAttackingObject)
	{
		Object* victim = getMachineGoalObject();

		if (victim == nullptr || victim->isEffectivelyDead())
		{
			// OpenCNC (multi-game 1.3.7): a squad's member: on to the next of its squad
			if (Object *next = nextSquadMember(source, victim))
			{
				getMachine()->setGoalObject(next);
				source->getAI()->setCurrentVictim(next);
				m_attackMachine->setGoalObject(next);
				return STATE_CONTINUE;
			}
			source->getAI()->notifyVictimIsDead();
			if (CC3DeployStyleAIUpdate::packsUpAfter(m_attackMachine))
				return CONVERT_SLEEP_TO_CONTINUE(m_attackMachine->updateStateMachine());
			return ra3AttackDone(getMachineOwner(), __LINE__);	// my, that was easy
		}

		if (victim)
		{
			source->getAI()->setCurrentVictim(victim);
		}

		if( victim->getTeam() != m_victimTeam )
		{
			// If, while I have been attacking my victim, it has lost its ability to attack
			//(a recently de-garrisoned building) I should bail here...
			// We are not sure whether the problem occurs here or sometime before, but this is an edge case failsafe for it
			// Steven calls this hack 'greasy,' and I agreesy.-Lorenzen
			AIUpdateInterface *ai = source->getAI();
			if (ai)
			{
				if( !victim->getStatusBits().test( OBJECT_STATUS_CAN_ATTACK ) )
				{
					if ( victim->getContain() != nullptr )
					{
						if (victim->getContain()->isGarrisonable() && (victim->getContain()->getContainCount() == 0) )
						{
							if ( source->getRelationship( victim ) == NEUTRAL )
							{
								ai->friend_setGoalObject(nullptr);
								if (victim==source->getTeam()->getTeamTargetObject()) {
									source->getTeam()->setTeamTargetObject(nullptr);
								}
								ai->notifyVictimIsDead();	// well, not "dead", but longer attackable
								return ra3AttackFail(getMachineOwner(), __LINE__);
							}
						}
					}
				}
			}
			//The team of the victim has changed since we began attacking it. Evaluate
			//whether or not we should keep attacking it.
			// order matters: we want to know if I consider it to be an enemy, not vice versa
			if( source->getRelationship( victim ) != ENEMIES)
			{
				ai->friend_setGoalObject(nullptr);
				if (victim==source->getTeam()->getTeamTargetObject()) {
					source->getTeam()->setTeamTargetObject(nullptr);
				}
				ai->notifyVictimIsDead();	// well, not "dead", but longer attackable
				return ra3AttackFail(getMachineOwner(), __LINE__);
			}
		}

		if (victim != m_attackMachine->getGoalObject())
		{
			// Our parent machine has changed the goal.  We need to reset to the new goal.  jba.
			m_attackMachine->setGoalObject( victim );
		}
	}

	// re-evaluate our weapon choice every frame, so the sub-states don't have to.

	// Something can happen to make none of our weapons work.  Return failure, or we will start shooting
	// our Primary (default pick) regardless of legality.
	Bool weaponPicked = chooseWeapon();
	if( !weaponPicked )
		return ra3AttackFail(getMachineOwner(), __LINE__);

	Weapon* curWeapon = source->getCurrentWeapon();

	// if we entered with a locked weapon (ie, a special weapon), then we will
	// only keep attacking as long as that weapon remains the cur weapon...
	// if anything ever changes that weapon, we exit attack mode immediately.
	if (m_lockedWeaponOnEnter != nullptr && m_lockedWeaponOnEnter != curWeapon)
		return ra3AttackFail(getMachineOwner(), __LINE__);

	// we've shot as many times as we are allowed to
	if (curWeapon == nullptr || curWeapon->getMaxShotCount() <= 0)
		return ra3AttackFail(getMachineOwner(), __LINE__);

	/**
	 * Run the attack state sub-machine.
	 * If the attack state machine returns anything other than CONTINUE,
	 * it has finished. Propagating the return code will cause
	 * the containing state machine to do the right thing.
	 * Note the use of CONVERT_SLEEP_TO_CONTINUE; even if the sub-machine
	 * sleeps, we still need to be called every frame.
	 */
	return CONVERT_SLEEP_TO_CONTINUE(m_attackMachine->updateStateMachine());
}

//----------------------------------------------------------------------------------------------------------
void AIAttackState::onExitSage( StateExitType status )
{
	USE_PERF_TIMER(AIAttackState)
	// nope, don't do this, since we may well still have it targeted
	// even though we're leaving this state. turn it off when we
	// turn it off when we do setCurrentVictim(nullptr).
	//addSelfAsTargeter(false);

	// destroy the attack machine
	deleteInstance(m_attackMachine);
	m_attackMachine = nullptr;

	Object *obj = getMachineOwner();
	// OpenCNC (IDA round 14, 14.2.4: 7EE5B0) the attack over: it left its aiming
	if (TheGlobalData->m_ra3Only)
	{
		if (RA3Weapon::ra3PreFirePerTargetSetOn())
			RA3WeaponSet::of(obj).ra3LeftAimAll();
		else if (obj->getCurrentWeapon())
			RA3Weapon::orNone(obj->getCurrentWeapon()).ra3LeftAim();
	}
	// (rules 4, E251 12-14, AI_FIRE14: R51-08) 14 the weapon's: left as it is (the other three off as before)
	if ( ra3AiFire14On() )
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK3( OBJECT_STATUS_IS_AIMING_WEAPON, OBJECT_STATUS_IS_ATTACKING, OBJECT_STATUS_IGNORING_STEALTH ) );
	else
	obj->clearStatus( MAKE_OBJECT_STATUS_MASK4( OBJECT_STATUS_IS_FIRING_WEAPON,
																							OBJECT_STATUS_IS_AIMING_WEAPON,
																							OBJECT_STATUS_IS_ATTACKING,
																							OBJECT_STATUS_IGNORING_STEALTH ) );
	obj->clearModelConditionState( MODELCONDITION_ATTACKING );
	// OpenCNC (Red Alert 3): its firing poses end with the attack (the engine leaves the last one on the model when
	// the attack is cut short: Tanya letting go of what her charge has destroyed)
	if (TheGlobalData->m_ra3Only)
	{
		RA3ObjectExtension::clearWeaponFiringConditions(obj);
		RA3WeaponSounds::stop(obj);// (R5.12) and its firing loops
	}

	obj->clearLeechRangeModeForAllWeapons();

	AIUpdateInterface *ai = obj->getAI();
	if (ai)
	{
		//ai->notifyVictimIsDead();	no, do NOT do this here.
		ai->setCurrentVictim(nullptr);
		for (int i = 0; i < MAX_TURRETS; ++i)
			ai->setTurretTargetObject((WhichTurretType)i, nullptr, FALSE);
		ai->friend_setGoalObject(nullptr);
	}
}

//----------------------------------------------------------------------------------------------------------
StateReturnType AIGuardState::updateSage()
{
	//DEBUG_LOG(("AIGuardState frame %d: %08lx",TheGameLogic->getFrame(),getMachineOwner()));

	if (m_guardMachine == nullptr)
	{
		return STATE_FAILURE; // We actually already exited.
	}

	// if all of our weapons are out of ammo, can't attack.
	// (this can happen for units which never auto-reload, like the Raptor)
	Object* owner = getMachineOwner();
	if( (owner->getAI()->getJetAIUpdate() || RA3JetAIUpdate::of(owner)) && owner->isOutOfAmmo() && !owner->isKindOf(KINDOF_PROJECTILE) && !owner->getTemplate()->isEnterGuard())
	{
		DEBUG_CRASH(("Hmm, this should probably never happen, since this case should be intercepted by JetAIUpdate"));
		return STATE_FAILURE;
	}

	getMachine()->lock("AIGuardState::update");	// We don't want to switch out of guard during the update.
	StateReturnType ret = m_guardMachine->updateStateMachine();
	getMachine()->unlock();
	return ret;
}

//----------------------------------------------------------------------------------------------------------
StateReturnType AIGuardRetaliateState::updateSage()
{
	//DEBUG_LOG(("AIGuardRetaliateState frame %d: %08lx",TheGameLogic->getFrame(),getMachineOwner()));

	if (m_guardRetaliateMachine == nullptr)
	{
		return STATE_FAILURE; // We actually already exited.
	}

	// if all of our weapons are out of ammo, can't attack.
	// (this can happen for units which never auto-reload, like the Raptor)
	Object* owner = getMachineOwner();
	if( (owner->getAI()->getJetAIUpdate() || RA3JetAIUpdate::of(owner)) && owner->isOutOfAmmo() && !owner->isKindOf(KINDOF_PROJECTILE) && !owner->getTemplate()->isEnterGuard())
	{
		DEBUG_CRASH(("Hmm, this should probably never happen, since this case should be intercepted by JetAIUpdate"));
		return STATE_FAILURE;
	}

	StateReturnType ret = m_guardRetaliateMachine->updateStateMachine();
	return ret;
}

//----------------------------------------------------------------------------------------------------------
// The SAGE games' root machine (SageAIStates.h; the addresses: Red Alert 3 1.12)
//----------------------------------------------------------------------------------------------------------
namespace
{
/// the states in Generals' order (the first is the default), with where their success and failure go
struct SageAIRow { Int state, success, failure; };
const SageAIRow SAGE_AI_ROWS[] =
{
	{ AI_IDLE, AI_IDLE, AI_IDLE },
	{ AI_MOVE_TO, AI_IDLE, AI_IDLE },
	{ AI_MOVE_OUT_OF_THE_WAY, AI_IDLE, AI_IDLE },
	{ AI_MOVE_AND_TIGHTEN, AI_IDLE, AI_IDLE },
	{ AI_MOVE_AWAY_FROM_REPULSORS, AI_WANDER_IN_PLACE, AI_WANDER_IN_PLACE },
	{ AI_WANDER_IN_PLACE, AI_MOVE_AWAY_FROM_REPULSORS, AI_MOVE_AWAY_FROM_REPULSORS },
	{ AI_ATTACK_MOVE_TO, AI_IDLE, AI_IDLE },
	{ AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM, AI_IDLE, AI_IDLE },
	{ AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, AI_IDLE, AI_IDLE },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_TEAM, AI_IDLE, AI_IDLE },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, AI_IDLE, AI_IDLE },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT, AI_IDLE, AI_IDLE },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT, AI_IDLE, AI_IDLE },
	{ AI_FOLLOW_PATH, AI_IDLE, AI_IDLE },
	{ AI_FOLLOW_EXITPRODUCTION_PATH, AI_IDLE, AI_IDLE },
	{ AI_MOVE_AND_EVACUATE, AI_IDLE, AI_IDLE },
	{ AI_MOVE_AND_EVACUATE_AND_EXIT, AI_MOVE_AND_DELETE, AI_MOVE_AND_DELETE },
	{ AI_MOVE_AND_DELETE, AI_IDLE, AI_IDLE },
	{ AI_WAIT, AI_IDLE, AI_IDLE },
	{ AI_ATTACK_POSITION, AI_IDLE, AI_IDLE },
	{ AI_ATTACK_OBJECT, AI_IDLE, AI_IDLE },
	{ AI_FORCE_ATTACK_OBJECT, AI_IDLE, AI_IDLE },
	{ AI_ATTACK_AND_FOLLOW_OBJECT, AI_IDLE, AI_IDLE },
	{ AI_ATTACK_SQUAD, AI_IDLE, AI_IDLE },
	{ AI_WANDER, AI_IDLE, AI_MOVE_AWAY_FROM_REPULSORS },
	{ AI_PANIC, AI_IDLE, AI_MOVE_AWAY_FROM_REPULSORS },
	{ AI_DEAD, AI_IDLE, AI_IDLE },
	{ AI_DOCK, AI_IDLE, AI_IDLE },
	{ AI_ENTER, AI_IDLE, AI_IDLE },
	{ AI_EXIT, AI_IDLE, AI_IDLE },
	{ AI_EXIT_INSTANTLY, AI_IDLE, AI_IDLE },
	{ AI_GUARD, AI_IDLE, AI_IDLE },
	{ AI_GUARD_TUNNEL_NETWORK, AI_IDLE, AI_IDLE },
	{ AI_GUARD_RETALIATE, AI_IDLE, AI_IDLE },
	{ AI_HUNT, AI_IDLE, AI_IDLE },
	{ AI_ATTACK_AREA, AI_IDLE, AI_IDLE },
	{ AI_FACE_OBJECT, AI_IDLE, AI_IDLE },
	{ AI_FACE_POSITION, AI_IDLE, AI_IDLE },
	{ AI_PICK_UP_CRATE, AI_IDLE, AI_IDLE },
	{ AI_RAPPEL_INTO, AI_IDLE, AI_IDLE },
	{ AI_BUSY, AI_IDLE, AI_IDLE },
};
}

SageAIStateMachine::SageAIStateMachine( Object *owner, AsciiString name ) : AIStateMachine( owner, name )
{
}

SageAIStateMachine::SageAIStateMachine( Object *owner, AsciiString name, StateID (*numberOf)( StateID aiStateType ) ) : AIStateMachine( owner, name )
{
	DEBUG_ASSERTCRASH(getOwner() && getOwner()->getAI(), ("An AI State Machine '%s' was constructed without an AIUpdateInterface", name.str()));
	for ( const SageAIRow &row : SAGE_AI_ROWS )
	{
		SageFsm::StateDef def = {};
		def.param = row.state;
		State *state = SageFsm::makeGenerals( this, def );
		if ( numberOf )
			defineState( numberOf( (StateID)row.state ), state, numberOf( (StateID)row.success ), numberOf( (StateID)row.failure ) );
		else
			defineState( (StateID)row.state, state, (StateID)row.success, (StateID)row.failure );
	}
}

SageAIStateMachine::~SageAIStateMachine()
{
}

//----------------------------------------------------------------------------------------------------------
/// 8233E0: as 1.12, which also gives back the goal kept while the temporary state ran (+144, +148)
StateReturnType SageAIStateMachine::updateStateMachine()
{
	//-extraLogging
	#if defined(RTS_DEBUG)
		Bool idle = getOwner()->getAI()->isIdle();
		if( !idle && TheGlobalData->m_extraLogging )
			DEBUG_LOG( ("%d - %s::update() start - %s", TheGameLogic->getFrame(), getCurrentStateName().str(), getOwner()->getTemplate()->getName().str() ) );
	#endif
	//end -extraLogging

	if (m_temporaryState)
	{
		// execute this state
		StateReturnType status = m_temporaryState->update();
		if (m_temporaryStateFramEnd < TheGameLogic->getFrame()) {
			// ran out of time.
			if (status == STATE_CONTINUE) {
				status = STATE_SUCCESS;
			}
		}
		if (status==STATE_CONTINUE)
		{
			//-extraLogging
			#if defined(RTS_DEBUG)
				if( !idle && TheGlobalData->m_extraLogging )
					DEBUG_LOG( (" - RETURN EARLY STATE_CONTINUE") );
			#endif
			//end -extraLogging

			return status;
		}

		// TheSuperHackers @bugfix Okladnoj 08/10/2026 Check that the temporary state still exists as it can be cleared from the state machine within the states update.
		// This only happens without RETAIL_COMPATIBLE_CRC, where clear() resets the temporary state.
		if (m_temporaryState)
		{
			m_temporaryState->onExit(EXIT_NORMAL);
			m_temporaryState = nullptr;
		}
	}
	StateReturnType retType = StateMachine::updateStateMachine();

	//-extraLogging
	#if defined(RTS_DEBUG)
		AsciiString result;
		if( TheGlobalData->m_extraLogging )
		{
			switch( retType )
			{
				case STATE_CONTINUE:
					result.format( "CONTINUE" );
					break;
				case STATE_SUCCESS:
					result.format( "SUCCESS" );
					break;
				case STATE_FAILURE:
					result.format( "FAILURE" );
					break;
				default:
					result.format( "UNKNOWN %d", retType );
					break;
			}
			if( !idle )
				DEBUG_LOG( (" - RETURNING %s", result.str() ) );
		}
	#endif
	//end -extraLogging

	return retType;
}

//----------------------------------------------------------------------------------------------------------
/// 8235C0: 1.12 ends the temporary state first
void SageAIStateMachine::clear()
{
	StateMachine::clear();
	m_goalPath.clear();
	m_goalWaypoint = nullptr;
	m_goalSquad = nullptr;

#if !RETAIL_COMPATIBLE_CRC
	if (m_temporaryState)
		m_temporaryState->onExit(EXIT_RESET);

	m_temporaryState = nullptr;
#endif

	AIUpdateInterface* ai = getOwner()->getAI();
	if (ai)
		ai->friend_notifyStateMachineChanged();
}

//----------------------------------------------------------------------------------------------------------
/// 823630: 1.12 ends the temporary state first
StateReturnType SageAIStateMachine::resetToDefaultState()
{
	StateReturnType tmp = StateMachine::resetToDefaultState();

	AIUpdateInterface* ai = getOwner()->getAI();
	if (ai)
		ai->friend_notifyStateMachineChanged();

	return tmp;
}

//----------------------------------------------------------------------------------------------------------
/// 823680: 1.12 ends the temporary state first
StateReturnType SageAIStateMachine::setState(StateID newStateID)
{
	// (OpenCNC S3-0) the callers give Generals' AIStateType: this machine's number for it
	newStateID = machineStateFor(newStateID);
	StateID oldID = getCurrentStateID();
	StateReturnType tmp = StateMachine::setState(newStateID);

	AIUpdateInterface* ai = getOwner()->getAI();
	if (ai && oldID != newStateID)
		ai->friend_notifyStateMachineChanged();

	return tmp;
}

//----------------------------------------------------------------------------------------------------------
/// 7F0140: as 1.12, which takes the locomotor's goal away (AI vt+624) before it enters the state
StateReturnType SageAIStateMachine::setTemporaryState( StateID newStateID, Int frameLimitCoount )

{
	// (OpenCNC S3-0) given as Generals' AIStateType
	newStateID = machineStateFor(newStateID);
	// extract the state associated with the given ID
	State *newState = internalGetState( newStateID );
	// Retail 0x00787500 / 0x00810BD0 has no Generals temporary-state override; aliasing m_temporaryState == m_currentState
	// on a singleton SageState destroys m_currentState->m_child on temporary-state exit and leaves m_currentState stuck forever.
	const char *droneIdleOld = GGC_LOGIC_ENV("GGC_RA3_DRONE_DETACH_IDLE_OLD");
	if (!(droneIdleOld != nullptr && droneIdleOld[0] == '1') &&
	    TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	    newState != nullptr && newStateID == getCurrentStateID())
	{
		if (m_temporaryState && m_temporaryState != newState)
			m_temporaryState->onExit(EXIT_RESET);
		m_temporaryState = nullptr;
		return setState(newStateID);
	}
#ifdef STATE_MACHINE_DEBUG
	if (getWantsDebugOutput())
	{
		StateID curState = INVALID_STATE_ID;
		if (m_temporaryState) {
			curState = m_temporaryState->getID();
		}
		DEBUG_LOG_RAW(("%d '%s' -(TEMP)- '%s' %x exit ", TheGameLogic->getFrame(), getOwner()->getTemplate()->getName().str(), getName().str(), this));
		if (m_temporaryState) {
			DEBUG_LOG_RAW((" '%s' ", m_temporaryState->getName().str()));
		} else {
			DEBUG_LOG_RAW((" INVALID_STATE_ID "));
		}
		if (newState) {
			DEBUG_LOG(("enter '%s'", newState->getName().str()));
		} else {
			DEBUG_LOG(("to INVALID_STATE"));
		}
	}
#endif
	if (m_temporaryState) {
		m_temporaryState->onExit(EXIT_RESET);
		m_temporaryState = nullptr;
	}
	if (newState) {
		m_temporaryState = newState;
		StateReturnType ret = m_temporaryState->onEnter();
		if (ret != STATE_CONTINUE) {
			m_temporaryState->onExit(EXIT_NORMAL);
			m_temporaryState = nullptr;
			return ret;
		}
		const Int FRAME_COUNT_MAX = 60*LOGICFRAMES_PER_SECOND;
		// If you need to up this check, ok, but 1 minute seems overly long for a temporary state override.  jba.
		DEBUG_ASSERTCRASH(frameLimitCoount<=FRAME_COUNT_MAX, ("Unusually long time to set temporary state."));
		if (frameLimitCoount>FRAME_COUNT_MAX) {
			frameLimitCoount = FRAME_COUNT_MAX;
		}
		m_temporaryStateFramEnd = TheGameLogic->getFrame()+frameLimitCoount;
		return ret;
	}
	return STATE_FAILURE;
}

//----------------------------------------------------------------------------------------------------------
// the idle, move and fire states: the SAGE games' and, for the states not cut from Generals' yet, Generals'
//----------------------------------------------------------------------------------------------------------
#define SAGE_IDLE_STATE SageAIIdleState
#define SAGE_MOVE_STATE SageAIInternalMoveToState
#define SAGE_FIRE_STATE SageAIAttackFireWeaponState
#include "SageAIStatesShared.inl"
#undef SAGE_IDLE_STATE
#undef SAGE_MOVE_STATE
#undef SAGE_FIRE_STATE
#define SAGE_IDLE_STATE AIIdleState
#define SAGE_MOVE_STATE AIInternalMoveToState
#define SAGE_FIRE_STATE AIAttackFireWeaponState
#include "SageAIStatesShared.inl"
#undef SAGE_IDLE_STATE
#undef SAGE_MOVE_STATE
#undef SAGE_FIRE_STATE

//----------------------------------------------------------------------------------------------------------
// the other states (each function: its address in Red Alert 3 1.12, and what is not the same there)
//----------------------------------------------------------------------------------------------------------
#define ALLOW_BACKTRACK

class SageAIAttackMoveStateMachine : public StateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageAIAttackMoveStateMachine, "SageAIAttackMoveStateMachine" );

public:

	SageAIAttackMoveStateMachine( Object *owner, AsciiString name );

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};

//----------------------------------------------------------------------------------------------------------
/// 7F8FB0: PARACHUTING (status 8), the AI vt+508, the byte +76: as 1.12
Bool SageAIInternalMoveToState::getAdjustsDestination() const
{
	const Object *obj = getMachineOwner();
	if (obj->testStatus(OBJECT_STATUS_PARACHUTING))
		return false;

	const AIUpdateInterface* ai = obj->getAI();
	if (ai && !ai->isAllowedToAdjustDestination())
		return false;

	return m_adjustDestinations;
}

//----------------------------------------------------------------------------------------------------------
/// 7F0460: as 1.12 (7A9580 also takes the machine's second point, +72, when it has one)
Bool SageAIInternalMoveToState::computePath()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();

	m_waitingForPath = true;
	ai->requestPath(&m_goalPosition, getAdjustsDestination());
	ai->friend_startingMove();
	return true;
}

//----------------------------------------------------------------------------------------------------------
void SageAIInternalMoveToState::crc( Xfer *xfer )
{
}

//----------------------------------------------------------------------------------------------------------
void SageAIInternalMoveToState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
	xfer->xferCoord3D(&m_goalPosition);
	xfer->xferUser(&m_goalLayer, sizeof(m_goalLayer));
	xfer->xferBool(&m_waitingForPath);
	xfer->xferCoord3D(&m_pathGoalPosition);
	xfer->xferUnsignedInt(&m_pathTimestamp);
	xfer->xferUnsignedInt(&m_blockedRepathTimestamp);
	xfer->xferBool(&m_adjustDestinations);
}

//----------------------------------------------------------------------------------------------------------
void SageAIInternalMoveToState::loadPostProcess()
{
	startMoveSound();
}

//----------------------------------------------------------------------------------------------------------
SageAIIdleState::SageAIIdleState( StateMachine *machine, SageAIIdleState::AIIdleTargetingType shouldLookForTargets ) :
	State( machine,"SageAIIdleState"),
	m_shouldLookForTargets(shouldLookForTargets == SageAIIdleState::LOOK_FOR_TARGETS)
{
		m_inited = FALSE;
		m_initialSleepOffset = -1;
		m_noEnterDraw = FALSE;
}

//----------------------------------------------------------------------------------------------------------
void SageAIIdleState::crc( Xfer *xfer )
{
}

//----------------------------------------------------------------------------------------------------------
void SageAIIdleState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	xfer->xferUnsignedShort(&m_initialSleepOffset);
	xfer->xferBool(&m_shouldLookForTargets);
	xfer->xferBool(&m_inited);
}

//----------------------------------------------------------------------------------------------------------
void SageAIIdleState::loadPostProcess()
{
}

//----------------------------------------------------------------------------------------------------------
SageAIMoveToState::SageAIMoveToState(StateMachine *machine) : m_isMoveTo(true), SageAIInternalMoveToState( machine, "SageAIMoveToState" )
{
	// m_isMoveTo is a boolean that specifies that this thing is ACTUALLY A MOVE TO.
	// child classes should set it false. (We don't have or want RTTI, so...)
}

//----------------------------------------------------------------------------------------------------------
/// 817EC0: as 1.12 but for the formation speed (none there)
StateReturnType SageAIMoveToState::onEnter()
{

	//Kris: 7/01/03 (Temporary debug hook for units not being able to leave maps)
	if( getMachineOwner()->testStatus( OBJECT_STATUS_RIDER8 ) )
	{
		int blah = 0;
		blah++;
	}
	setAdjustsDestination(true);

	//If we have a goal object and are trying to ignore it as an obstacle...
	//This is used in the case of units trying to get really close.
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if( getMachineGoalObject() )
	{
		if( ai && getMachineGoalObject()->getID() == ai->getIgnoredObstacleID() )
		{
			setAdjustsDestination( false );
		}
	}

	// if we have a goal object, move to it, otherwise move to goal position
	if (getMachineGoalObject())	{
		m_goalPosition = *getMachineGoalObject()->getPosition();
		if (getMachineOwner()->isKindOf(KINDOF_PROJECTILE)) {
			Real halfHeight = getMachineGoalObject()->getGeometryInfo().getMaxHeightAbovePosition()/2.0f;
			m_goalPosition.z += halfHeight;
			if (getMachineGoalObject()->getPosition()->z < m_goalPosition.z) {
				m_goalPosition.z += halfHeight;
			}
		}
	} else
		m_goalPosition = *getMachineGoalPosition();

	StateReturnType ret = SageAIInternalMoveToState::onEnter();
	if (getMachineOwner()->getFormationID() != NO_FORMATION_ID) {
		AIGroup *group = ai->getGroup();
		if (group) {
			Real speed = group->getSpeed();
			ai->setDesiredSpeed(speed);
		}
	}
	return ret;
}

//----------------------------------------------------------------------------------------------------------
/// 8089F0: as 1.12 but for the mood's attack-move (none there)
StateReturnType SageAIMoveToState::update()
{
	AIUpdateInterface *ai = getMachineOwner()->getAI();

	//Kris: 7/01/03 (Temporary debug hook for units not being able to leave maps)
	if( getMachineOwner()->testStatus( OBJECT_STATUS_RIDER8 ) )
	{
		Int blah = 0;
		blah++;
	}

	UnsignedInt adjustment = ai->getMoodMatrixActionAdjustment(MM_Action_Move);
	if (m_isMoveTo && (adjustment & MAA_Action_To_AttackMove))
		ai->aiAttackMoveToPosition(&m_goalPosition, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);

	// if we have a goal object, move to it, as it may have moved
	Object* goalObj = getMachineGoalObject();
	Object *obj = getMachineOwner();
	if (goalObj)
	{
		m_goalPosition = *goalObj->getPosition();
		Bool gotPhysics = obj->getPhysics()!=nullptr && goalObj->getPhysics()!=nullptr;
		Bool isMissile = obj->isKindOf(KINDOF_PROJECTILE);
		if (isMissile) {
			Real halfHeight = getMachineGoalObject()->getGeometryInfo().getMaxHeightAbovePosition()/2.0f;
			m_goalPosition.z += halfHeight;
			Real zDelta = m_goalPosition.z - obj->getPosition()->z;
			if (zDelta>0) {
				m_goalPosition.z += zDelta;
			}
		}
		//gotPhysics = false;
		if (gotPhysics && isMissile && !goalObj->isKindOf(KINDOF_IMMOBILE)) {
			Coord3D ourPos = *obj->getPosition();
			Coord3D delta;
			delta.x = m_goalPosition.x - ourPos.x;
			delta.y = m_goalPosition.y - ourPos.y;
			delta.z = m_goalPosition.z - ourPos.z;
			Real mySpeed = obj->getPhysics()->getVelocityMagnitude();
			Real goalSpeed = goalObj->getPhysics()->getVelocityMagnitude();
			if (mySpeed<5.0f) mySpeed = 5.0f; // avoid divide by 0.
			Real leadDistance = (0.5*delta.length()) * goalSpeed / mySpeed;
			Coord3D dir;
			goalObj->getUnitDirectionVector3D(dir);
			m_goalPosition.x += dir.x*leadDistance;
			m_goalPosition.y += dir.y*leadDistance;
			m_goalPosition.z += dir.z*leadDistance;
		}
		//DEBUG_LOG(("update goal pos to %f %f %f",m_goalPosition.x,m_goalPosition.y,m_goalPosition.z));
	} else {
		Bool isMissile = obj->isKindOf(KINDOF_PROJECTILE);
		if (isMissile) {
			// When missiles are moving uphill, they need to start up quickly to clear hills.  jba.
			m_goalPosition = *getMachineGoalPosition();
			Real zDelta = m_goalPosition.z - obj->getPosition()->z;
			if (zDelta>0) {
				m_goalPosition.z += zDelta;
			}
		}

	}

	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------------------
/// 8089B0
void SageAIMoveToState::onExit( StateExitType status )
{
	SageAIInternalMoveToState::onExit( status );
	// OpenCNC (rules 4, R40D-6) Generals' move to a point stands for the original's state 1 UnitAIMoveToGoalState (cleanup
	// 7F6D30, E1: no path kept without status 157), not for SageAIInternalMoveToState's 808370 (SageAIAttackMoveToState too)
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(getMachineOwner()))
		ra3Ai->ra3MoveEndAs7F6D30();
	// OpenCNC (rules 4, M3 item 2): Red Alert 3's move on a path ends: its speed cap goes (802FD0, the onExit of
	// UnitAIMoveOnPathState 86: round 17's state_defs.tsv, E2)
	RA3Push::onMoveStateExit( getMachineOwner() );
}

//----------------------------------------------------------------------------------------------------------
/// 818070: as 1.12; it also sets the model condition 150 MOVING_OUT_OF_THE_WAY (ours has none)
StateReturnType SageAIMoveOutOfTheWayState::onEnter()
{
	setAdjustsDestination(true);
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();

	if (ai->getPath()==nullptr) {
		// Must have existing path.
		return STATE_FAILURE;
	}
	m_goalPosition = *ai->getPath()->getLastNode()->getPosition();
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
/// 7F05D0: only the waiting flag there
Bool SageAIMoveOutOfTheWayState::computePath()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	m_waitingForPath = true;
	if (ai->isBlockedAndStuck()) {
		ai->setCanPathThroughUnits(true);
		return true; // don't repath, just stop.
	}
	return true; // just use the existing path.  See above.
}

//----------------------------------------------------------------------------------------------------------
/// 808CD0: the base's alone there
StateReturnType SageAIMoveOutOfTheWayState::update()
{
	if (getMachineOwner()->isEffectivelyDead()) {
		return STATE_SUCCESS;
	}
	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------------------
/// 808CE0: as 1.12; the model condition 150 off
void SageAIMoveOutOfTheWayState::onExit( StateExitType status )
{
	SageAIInternalMoveToState::onExit(status);
	RA3Push::onMoveStateExit( getMachineOwner() );	// (OpenCNC, rules 4 M3: 803120's 86 as SageAIMoveToState)
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (ai) {
		ai->destroyPath();
		ai->setCanPathThroughUnits(false);
		ai->clearMoveOutOfWay();
	}
}

//----------------------------------------------------------------------------------------------------------
void SageAIMoveAndTightenState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIMoveAndTightenState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
	SageAIInternalMoveToState::xfer(xfer);
	xfer->xferInt(&m_okToRepathTimes);
	xfer->xferBool(&m_checkForPath);
}

//----------------------------------------------------------------------------------------------------------
void SageAIMoveAndTightenState::loadPostProcess()
{
	SageAIInternalMoveToState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 8180F0: as 1.12
StateReturnType SageAIMoveAndTightenState::onEnter()
{
	setAdjustsDestination(false);
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	m_okToRepathTimes = 1;
	m_checkForPath = true;
	TheAI->pathfinder()->removeGoal(obj);
	m_goalPosition = *getMachineGoalPosition();
	ai->requestApproachPath(&m_goalPosition);
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
/// 808D60: as 1.12
StateReturnType SageAIMoveAndTightenState::update()
{
	if (m_checkForPath) {
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		Path *thePath = ai->getPath();
		if (thePath && !ai->isWaitingForPath()) {
			setAdjustsDestination(true);
			m_checkForPath = false;
		}
	}
	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------------------
/// 7A8B70: always yes there
Bool SageAIMoveAndTightenState::computePath()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if (ai->isBlockedAndStuck()) {
		if (m_okToRepathTimes>0) {
			m_okToRepathTimes--;
			m_waitingForPath = true;
			ai->requestPath(&m_goalPosition, true);
			return true;
		}
		//DEBUG_LOG(("SageAIMoveAndTightenState::computePath - stuck, failing."));
		return false;		 // don't repath for now.  jba.
	}
	return true; // just use the existing path.  See above.
}

//----------------------------------------------------------------------------------------------------------
/// 8181E0: as 1.12
StateReturnType SageAIMoveAwayFromRepulsorsState::onEnter()
{
	setAdjustsDestination(false);
	Object *obj = getMachineOwner();
	Object* enemy = TheAI->findClosestRepulsor(getMachineOwner(), obj->getVisionRange());
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (!enemy || !ai) {
		return STATE_FAILURE;
	}
	ai->chooseLocomotorSet(LOCOMOTORSET_PANIC);

	if (obj)
	{
		obj->setModelConditionState(MODELCONDITION_PANICKING);
	}
	m_okToRepathTimes = 1;
	m_checkForPath = true;
	TheAI->pathfinder()->removeGoal(obj);
	ai->requestSafePath(enemy->getID());
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
/// 808E00: as 1.12
StateReturnType SageAIMoveAwayFromRepulsorsState::update()
{
	if (m_checkForPath) {
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		Path *thePath = ai->getPath();
		if (thePath && !ai->isWaitingForPath()) {
			m_goalPosition = *thePath->getLastNode()->getPosition();
			setAdjustsDestination(false);
			m_checkForPath = false;
		}
	}
	return SageAIInternalMoveToState::update();
}

//----------------------------------------------------------------------------------------------------------
/// 7F0860: as 1.12
Bool SageAIMoveAwayFromRepulsorsState::computePath()
{
	if (m_okToRepathTimes>0) {
		m_okToRepathTimes--;
		return true;
	}
	return false;  // don't recompute path, just stop moving.
}

//----------------------------------------------------------------------------------------------------------
/// 808E50: as 1.12
void SageAIMoveAwayFromRepulsorsState::onExit( StateExitType status )
{
	SageAIInternalMoveToState::onExit( status );
	Object *obj = getMachineOwner();
	if (obj)
	{
		obj->clearModelConditionState(MODELCONDITION_PANICKING);
	}
}

//----------------------------------------------------------------------------------------------------------
/// 7F09E0: as 1.12
Bool SageAIPickUpCrateState::computePath()
{
	return SageAIInternalMoveToState::computePath();
}

//----------------------------------------------------------------------------------------------------------
void SageAIPickUpCrateState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIPickUpCrateState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
  SageAIInternalMoveToState::xfer( xfer );

	xfer->xferInt(&m_delayCounter);
	xfer->xferCoord3D(&m_goalPosition);

}

//----------------------------------------------------------------------------------------------------------
void SageAIPickUpCrateState::loadPostProcess()
{
 // extend base class
  SageAIInternalMoveToState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 7F09A0: as 1.12
StateReturnType SageAIPickUpCrateState::onEnter()
{
	Object* goalObj = getMachineGoalObject();
	if (!goalObj) {
		return STATE_FAILURE;
	}
	setAdjustsDestination(true);
	m_goalPosition = *goalObj->getPosition();
	m_delayCounter = 3;
	return STATE_CONTINUE;

}

//----------------------------------------------------------------------------------------------------------
/// 808C60: as 1.12
void SageAIPickUpCrateState::onExit( StateExitType status )
{
	SageAIInternalMoveToState::onExit( status );

}

//----------------------------------------------------------------------------------------------------------
/// 81A070: as 1.12
StateReturnType SageAIPickUpCrateState::update()
{
			/// @todo srj -- find a way to sleep for a number of frames here, if possible

	if (m_delayCounter) {
		m_delayCounter--;
		if (m_delayCounter == 0) {
			return SageAIInternalMoveToState::onEnter();
		}
		return STATE_CONTINUE;
	}
	// do movement
	StateReturnType status = SageAIInternalMoveToState::update();

	return status;
}

//----------------------------------------------------------------------------------------------------------
void SageAIAttackMoveStateMachine::crc( Xfer *xfer )
{
	StateMachine::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIAttackMoveStateMachine::xfer( Xfer *xfer )
{
	XferVersion cv = 1;
	XferVersion v = cv;
	xfer->xferVersion( &v, cv );

	StateMachine::xfer(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIAttackMoveStateMachine::loadPostProcess()
{
	StateMachine::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 816990 / 8088E0: the rows 0, 39, 10, all going to 0: as 1.12
SageAIAttackMoveStateMachine::SageAIAttackMoveStateMachine(Object *owner, AsciiString name) : StateMachine(owner, name)
{
	// order matters: first state is the default state.
	defineState( AI_IDLE, newInstance(SageAIIdleState)( this, SageAIIdleState::DO_NOT_LOOK_FOR_TARGETS ), AI_IDLE, AI_IDLE );
	defineState( AI_PICK_UP_CRATE, newInstance(SageAIPickUpCrateState)( this ), AI_IDLE, AI_IDLE );
	defineState( AI_ATTACK_OBJECT,	newInstance(AIAttackState)(this, false, true, false, nullptr ), AI_IDLE, AI_IDLE);
}

//----------------------------------------------------------------------------------------------------------
SageAIAttackMoveStateMachine::~SageAIAttackMoveStateMachine()
{
}

//----------------------------------------------------------------------------------------------------------
SageAIAttackMoveToState::SageAIAttackMoveToState( StateMachine *machine ) : SageAIMoveToState(machine)
{
#ifdef STATE_MACHINE_DEBUG
	setName("SageAIAttackMoveToState");
#endif	// set up the state
	m_isMoveTo = false;
	m_frameToSleepUntil = 0;
	m_retryCount = ATTACK_RETRY_COUNT;
	m_attackMoveMachine = newInstance(SageAIAttackMoveStateMachine)(getMachineOwner(), "AIAttackMoveMachine");
	m_attackMoveMachine->initDefaultState();
}

//----------------------------------------------------------------------------------------------------------
SageAIAttackMoveToState::~SageAIAttackMoveToState()
{
	deleteInstance(m_attackMoveMachine);
}

//----------------------------------------------------------------------------------------------------------
void SageAIAttackMoveToState::crc( Xfer *xfer )
{
}

//----------------------------------------------------------------------------------------------------------
void SageAIAttackMoveToState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 2;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
  SageAIMoveToState::xfer( xfer );

	if (version>=2) {
		xfer->xferUnsignedInt(&m_frameToSleepUntil);
		xfer->xferInt(&m_retryCount);
	}
	xfer->xferSnapshot(m_attackMoveMachine);
}

//----------------------------------------------------------------------------------------------------------
void SageAIAttackMoveToState::loadPostProcess()
{
}

//----------------------------------------------------------------------------------------------------------
#ifdef STATE_MACHINE_DEBUG
AsciiString SageAIAttackMoveToState::getName(  ) const
{
	AsciiString name = m_name;
	name.concat("/");
	if (m_attackMoveMachine) name.concat(m_attackMoveMachine->getCurrentStateName());
	else name.concat("*null m_deployMachine");
	return name;
}
#endif

//----------------------------------------------------------------------------------------------------------
/// 81A990: as 1.12
StateReturnType SageAIAttackMoveToState::onEnter()
{
	Object *owner = getMachineOwner();
	AIUpdateInterface *ai = owner->getAI();
	m_attackMoveMachine->clear();
	m_attackMoveMachine->setState( AI_IDLE );
	m_commandSrc = ai->getLastCommandSource();
	m_retryCount = ATTACK_RETRY_COUNT;
	m_frameToSleepUntil = 0;
	// OpenCNC (rules 4, result-A package 1; R41A-4, E2: 81A990, the original's SageAIAttackMoveToState enter, sets the model
	// condition 153 ATTACK_MOVING; 80C1E0, its exit, clears it) ATTACK_MOVING on (the miners' neutral attack-moves; all of them
	// with GGC_RA3_ATTACKMOVE_OLD=1 / GGC_RA3_JET33_OLD=1). GGC_RA3_ATTACKMOVE_MC153_OLD=1: not
	if ( RA3AIUpdateInterface::ra3AttackMoveMc153On() )
		owner->setModelConditionState( MODELCONDITION_ATTACK_MOVING );

	return SageAIMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
/// 80C1E0: as 1.12
void SageAIAttackMoveToState::onExit( StateExitType status )
{
	m_attackMoveMachine->setState(AI_IDLE);
	SageAIMoveToState::onExit(status);
	if ( RA3AIUpdateInterface::ra3AttackMoveMc153On() )	// (rules 4, result-A package 1: 80C1E0)
		getMachineOwner()->clearModelConditionState( MODELCONDITION_ATTACK_MOVING );
}

//----------------------------------------------------------------------------------------------------------
/// 823B90: as 1.12 but for the jets' reload test (none there) and the distance given up at (160 there)
StateReturnType SageAIAttackMoveToState::update()
{

	Object *owner = getMachineOwner();
	AIUpdateInterface *ai = owner->getAI();

	Bool forceRetargetThisFrame = false;
	Bool shouldRepathThisFrame = false;

	JetAIUpdate *jetAI = ai->getJetAIUpdate();
	RA3JetAIUpdate *ra3JetAI = RA3JetAIUpdate::fromAI(ai);
	if( (jetAI && jetAI->isOutOfSpecialReloadAmmo()) || (ra3JetAI && ra3JetAI->isOutOfSpecialReloadAmmo()) )
	{
		//We need to return to base to reload!
		return ra3AttackDone(getMachineOwner(), __LINE__);
	}

	if (!m_attackMoveMachine->isInIdleState())
	{
		ai->setLocomotorGoalNone();
		owner->clearModelConditionState(MODELCONDITION_MOVING);
		m_attackMoveMachine->updateStateMachine();

		// if the machine is now idling, then we need to attempt to get a new target
		if (m_attackMoveMachine->isInIdleState()) {
			forceRetargetThisFrame = true;
			shouldRepathThisFrame = true;
			ai->friend_setLastCommandSource(m_commandSrc);
		} else {
			return STATE_CONTINUE;
		}
	}

	if (m_attackMoveMachine->isInIdleState())
	{

		// Check to see if we have created a crate we need to pick up.
		Object* crate = ai->checkForCrateToPickup();
		if (crate)
		{
			m_attackMoveMachine->setGoalObject(crate);
			m_attackMoveMachine->setState( AI_PICK_UP_CRATE );
			return STATE_CONTINUE;
		}

		Object* nextObjectToAttack;
		nextObjectToAttack = ai->getNextMoodTarget( !forceRetargetThisFrame, false );
		if (nextObjectToAttack != nullptr)
		{
			ai->friend_endingMove();
			m_attackMoveMachine->setGoalObject(nextObjectToAttack);
			m_attackMoveMachine->setState( AI_ATTACK_OBJECT );
			shouldRepathThisFrame = false;	// we're about to drop out of this function, but this is semantic emphasis.
			// Note that we picked up this command from the ai.
			ai->friend_setLastCommandSource(CMD_FROM_AI);
			// we don't want an update to take place 'till next frame.
			return STATE_CONTINUE;
		}
	}

	if (m_frameToSleepUntil>TheGameLogic->getFrame()) {
		return STATE_CONTINUE;
	} else if (m_frameToSleepUntil == TheGameLogic->getFrame()) {
		shouldRepathThisFrame = true;
	}

	if (shouldRepathThisFrame)
	{
		SageAIMoveToState::onEnter();
		forceRepath();
	}

	StateReturnType ret = SageAIMoveToState::update();
	if (ret != STATE_CONTINUE) {
		if (m_retryCount<1) return ret;
		/* check for close enough. */
		Real distSqr = sqr(owner->getPosition()->x - m_pathGoalPosition.x) + sqr(owner->getPosition()->y-m_pathGoalPosition.y);
		if (distSqr < sqr(ATTACK_CLOSE_ENOUGH_CELLS*PATHFIND_CELL_SIZE_F)) {
			return ret;
		}
		DEBUG_LOG(("SageAIAttackMoveToState::update Distance from goal %f, retrying.", sqrt(distSqr)));

		ret = STATE_CONTINUE;
		m_retryCount--;
		// Sleep 3 seconds.  We can attack during these frames, just not move.
		m_frameToSleepUntil = TheGameLogic->getFrame() + 3*LOGICFRAMES_PER_SECOND;
	}
	return ret;
}

//----------------------------------------------------------------------------------------------------------
/// 7F0A40: as 1.12
const Waypoint * SageAIFollowWaypointPathState::getNextWaypoint()
{
#ifdef ALLOW_BACKTRACK
	Int linkCount = m_currentWaypoint->getNumLinks();
	Int which = GameLogicRandomValue( 0, linkCount-1 );
	const Waypoint *nextWay = m_currentWaypoint->getLink( which );
	m_priorWaypoint = m_currentWaypoint;

	getMachine()->setGoalPosition(m_currentWaypoint->getLocation());// THANKS, JOHN
	return nextWay;
#else
	if (!hasNextWaypoint()) {
		m_priorWaypoint = m_currentWaypoint;
		return nullptr;
	}
	Int skip = -1;
	Int i;
	Int linkCount = m_currentWaypoint->getNumLinks();
	for (i=0; i<linkCount; i++) {
		if (m_priorWaypoint == m_currentWaypoint->getLink(i)) {
			skip = i;
			break;
		}
	}
	Int which = 0;
	if (skip >= 0) {
		which = GameLogicRandomValue( 0, linkCount-2 );
		if (which == skip) which = linkCount-1;
	}	else {
		// pick a random link
		which = GameLogicRandomValue( 0, linkCount-1 );
	}
	const Waypoint *nextWay = m_currentWaypoint->getLink( which );
	m_priorWaypoint = m_currentWaypoint;
	return nextWay;
#endif
}

//----------------------------------------------------------------------------------------------------------
/// 81AB30, 80C280: the count of links (+76) above 0: as 1.12
Bool SageAIFollowWaypointPathState::hasNextWaypoint()
{
#ifdef ALLOW_BACKTRACK
	return m_currentWaypoint->getNumLinks()>0;
#else
	if (m_currentWaypoint->getNumLinks()==0) {
		return false; // no links, no next.
	}
	if (m_priorWaypoint==nullptr) {
		return m_currentWaypoint->getNumLinks()>0;
	}
	if (m_currentWaypoint->getNumLinks()>1) {
		// Two links, always works.
		return true;
	}
	// We have a prior waypoint, and 1 link.
	if (m_priorWaypoint == m_currentWaypoint->getLink(0)) {
		return false; // don't go back to same waypoint.
	}
	return true;
#endif
}

//----------------------------------------------------------------------------------------------------------
/// 7FB340: as 1.12 (2.0 to begin with there, a tenth of its cell of 20)
Real SageAIFollowWaypointPathState::calcExtraPathDistance()
{
	Real extra = PATHFIND_CELL_SIZE_F/10.0f;
	const Waypoint *curWay = m_currentWaypoint;
	Int limit = 5; // just look ahead 5, in case of circular paths.  jba
	while (curWay && limit>0) {
		limit--;
		Int linkCount = curWay->getNumLinks();
		if (linkCount == 0) return extra;
		Int which = 0;
		const Waypoint *nextWay = curWay->getLink( which );
		Coord2D delta;
		delta.x = nextWay->getLocation()->x - curWay->getLocation()->x;
		delta.y = nextWay->getLocation()->y - curWay->getLocation()->y;
		extra += delta.length();
		curWay = nextWay;
	}
	return extra;
}

//----------------------------------------------------------------------------------------------------------
/// 80C280: no wall there; the group offset turned (805040) for a unit with a formation
void SageAIFollowWaypointPathState::computeGoal(Bool useGroupOffsets)
{
	if (m_currentWaypoint == nullptr)
		return;

	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	Coord3D dest = *m_currentWaypoint->getLocation();

	m_goalLayer = LAYER_GROUND; // waypoints are always on the ground.

	if (TheAI->pathfinder()->isPointOnWall(&dest)) {
		// except when they're on the wall.  jba.
		dest.z = TheAI->pathfinder()->getWallHeight();
		m_goalLayer = LAYER_WALL;
	}

	ai->setPathExtraDistance(calcExtraPathDistance());
	if (hasNextWaypoint()) {
		// We are in the middle of a path, so don't set the final goal location yet.
		setAdjustsDestination(false);
	} else {
		setAdjustsDestination(true);
		// urg. hacky. if we are a projectile on the last segment, turn on precise z-pos.
		if (obj->isKindOf(KINDOF_PROJECTILE))
		{
			if (ai)
				ai->setCurLocomotorUsePreciseZPos(true);
		}
	}

#define NO_ROTATE_OFFSETS
#ifdef ROTATE_OFFSETS
	Real dx = (dest.x) - (obj->getPosition()->x - m_groupOffset.x);
	Real dy = (dest.y) - (obj->getPosition()->y - m_groupOffset.y);
	Real angle;
	if (m_priorWaypoint) {
		dx = dest.x - m_priorWaypoint->getLocation()->x;
		dy = dest.y - m_priorWaypoint->getLocation()->y;
		angle = DETMATH_atan2(dy, dx);
		Real deltaAngle = angle - m_angle;
		Real s = DETMATH_sin(deltaAngle);
		Real c = DETMATH_cos(deltaAngle);
		Real x = m_groupOffset.x * c - m_groupOffset.y * s;
		Real y = m_groupOffset.y * c + m_groupOffset.x * s;
		m_groupOffset.x = x;
		m_groupOffset.y = y;
	}	else {
		angle = DETMATH_atan2(dy, dx);
	}
	m_angle = angle;
#endif


	m_goalPosition = dest;
	m_goalPosition.x += m_groupOffset.x;
	m_goalPosition.y += m_groupOffset.y;
	if (m_goalLayer == LAYER_WALL) {
		if (!TheAI->pathfinder()->isPointOnWall(&m_goalPosition)) {
			m_goalPosition = dest;
		}
	} else {
		m_goalPosition.z = TheTerrainLogic->getGroundHeight(m_goalPosition.x, m_goalPosition.y);
	}
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);

	if (extent.containsWithin(dest.asCoord2D())) {
		// The waypoint is on the map.  Check & see if the adjusted position is off map [8/28/2003]
		if (!extent.containsWithin(m_goalPosition.asCoord2D())) {
			// clamp to in region. [8/28/2003]
			if (m_goalPosition.x < extent.lo.x+PATHFIND_CELL_SIZE_F) {
				m_goalPosition.x = extent.lo.x+PATHFIND_CELL_SIZE_F;
			}
			if (m_goalPosition.y < extent.lo.y+PATHFIND_CELL_SIZE_F) {
				m_goalPosition.y = extent.lo.y+PATHFIND_CELL_SIZE_F;
			}
			if (m_goalPosition.x > extent.hi.x-PATHFIND_CELL_SIZE_F) {
				m_goalPosition.x = extent.hi.x-PATHFIND_CELL_SIZE_F;
			}
			if (m_goalPosition.y > extent.hi.y-PATHFIND_CELL_SIZE_F) {
				m_goalPosition.y = extent.hi.y-PATHFIND_CELL_SIZE_F;
			}
		}
	}

	if (!extent.containsWithin(m_goalPosition.asCoord2D())) {
		setAdjustsDestination(false); // moving off the map.
		ai->setCurLocomotorAllowInvalidPosition(true); // allow it to move off the map.
		m_appendGoalPosition = true; // Moving off the map.
	}
}

//----------------------------------------------------------------------------------------------------------
void SageAIFollowWaypointPathState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIFollowWaypointPathState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	SageAIInternalMoveToState::xfer(xfer);

	xfer->xferCoord2D(&m_groupOffset);
	xfer->xferReal(&m_angle);
	xfer->xferInt(&m_framesSleeping);

	UnsignedInt id = INVALID_WAYPOINT_ID;
	if (m_currentWaypoint) {
		id = m_currentWaypoint->getID();
	}
	xfer->xferUnsignedInt(&id);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_currentWaypoint = TheTerrainLogic->getWaypointByID(id);
	}
	id = INVALID_WAYPOINT_ID;
	if (m_priorWaypoint) {
		id = m_priorWaypoint->getID();
	}
	xfer->xferUnsignedInt(&id);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_priorWaypoint = TheTerrainLogic->getWaypointByID(id);
	}

	xfer->xferBool(&m_appendGoalPosition);
}

//----------------------------------------------------------------------------------------------------------
void SageAIFollowWaypointPathState::loadPostProcess()
{
	SageAIInternalMoveToState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 81AB30: as 1.12 but for the group offset (the kept one for a unit with a formation, else at most 300 long)
StateReturnType SageAIFollowWaypointPathState::onEnter()
{
	m_appendGoalPosition = false; // not moving off the map at this point.
	m_priorWaypoint = nullptr;
	m_currentWaypoint = ((AIStateMachine *)getMachine())->getGoalWaypoint();
	AIUpdateInterface *ai = getMachineOwner()->getAI();

	if (m_currentWaypoint == nullptr && !m_moveAsGroup)		return STATE_FAILURE;

	getMachine()->setGoalPosition(m_currentWaypoint->getLocation());

	m_framesSleeping = 0;
	m_groupOffset.x = m_groupOffset.y = 0;

	Object *obj = getMachineOwner();
/*	Interesting thought experiment.  Didn't work well. jba
	Real distSqrLimit = 9*obj->getGeometryInfo().getMajorRadius()*obj->getGeometryInfo().getMajorRadius();
	const Waypoint *way = m_currentWaypoint;
	Bool doPrecise = false;
	while (way) {
		if (way->getNext()) {
			Real dx = way->getLocation()->x - way->getNext()->getLocation()->x;
			Real dy = way->getLocation()->y - way->getNext()->getLocation()->y;
			Real distSqr = dx*dx + dy*dy;
			if (distSqr < distSqrLimit) {
				doPrecise = true;
			}
		}
		way = way->getNext();
	}
	if (doPrecise && ai->getCurLocomotor()) {
		//ai->getCurLocomotor()->setUltraAccurate(true);
	}
*/


	Real speed = FAST_AS_POSSIBLE;
	if (m_moveAsGroup && m_currentWaypoint) {
		obj->getTeam()->setCurrentWaypoint(m_currentWaypoint);
		AIGroup *group = ai->getGroup();
		if (group) {
			speed = group->getSpeed();
			Coord3D center;

			group->getCenter( &center );
			m_groupOffset.x = obj->getPosition()->x - center.x;
			m_groupOffset.y = obj->getPosition()->y - center.y;
		}
	}
	if (m_currentWaypoint==nullptr && m_moveAsGroup) {
		m_currentWaypoint = obj->getTeam()->getCurrentWaypoint();
	}
	// set initial movement goal
	computeGoal(m_moveAsGroup);
	StateReturnType ret = SageAIInternalMoveToState::onEnter();

	ai->setDesiredSpeed(speed);

	// Update the extra path distance.   SageAIInternalMoveToState::onEnter resets it.
	ai->setPathExtraDistance(calcExtraPathDistance());
	if (hasNextWaypoint()) {
		// We are in the middle of a path, so don't set the final goal location yet.
		setAdjustsDestination(false);
	} else {
		setAdjustsDestination(ai->isDoingGroundMovement());
		if (getAdjustsDestination()) {
			if (!TheAI->pathfinder()->adjustDestination(getMachineOwner(), ai->getPathfindLocoProps(), &m_goalPosition)) {
				DEBUG_LOG(("Breaking out of follow waypoint path"));
				return STATE_FAILURE;
			}
			TheAI->pathfinder()->updateGoal(getMachineOwner(), &m_goalPosition, m_goalLayer);
		}
		// urg. hacky. if we are a projectile on the last segment, turn on precise z-pos.
		if (obj->isKindOf(KINDOF_PROJECTILE))
		{
			if (ai)
				ai->setCurLocomotorUsePreciseZPos(true);
		}
	}
	if (ret != STATE_CONTINUE) {
		DEBUG_LOG(("Breaking out of follow waypoint path"));
	}
	return ret;
}

//----------------------------------------------------------------------------------------------------------
/// 80C4A0: precise height off; the ultra accuracy is not touched there
void SageAIFollowWaypointPathState::onExit( StateExitType status )
{
	SageAIInternalMoveToState::onExit( status );

	// turn off precision-z-pos when we exit, just in case.
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (ai) {
		ai->setCurLocomotorUsePreciseZPos(false);
		ai->setCurLocomotorUltraAccurate(false);
	}
}

//----------------------------------------------------------------------------------------------------------
/// 823F20: as 1.12 but for the mood's attack-follow (none there)
StateReturnType SageAIFollowWaypointPathState::update()
{
	if (m_framesSleeping>0) {
		m_framesSleeping--;
		return STATE_CONTINUE;
	}
	Object *obj = getMachineOwner();
 	AIUpdateInterface *ai = obj->getAI();


	getMachine()->setGoalPosition(m_currentWaypoint->getLocation());

	UnsignedInt adjustment = ai->getMoodMatrixActionAdjustment(MM_Action_Move);
	if (m_isFollowWaypointPathState && (adjustment & MAA_Action_To_AttackMove))	{
		if (m_moveAsGroup) {
			ai->aiAttackFollowWaypointPathAsTeam(m_currentWaypoint, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}	else {
			ai->aiAttackFollowWaypointPath(m_currentWaypoint, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
	}

	if (m_appendGoalPosition) {
		Path *thePath = ai->getPath();
		if (!ai->isWaitingForPath() && ai->getPath()) {
			//Coord3D pathEnd = *thePath->getLastNode()->getPosition();
			thePath->appendNode(&m_goalPosition, LAYER_GROUND);	// waypoints are always on the ground.
			m_appendGoalPosition = false; // just did it.
		}
	}
	if (m_moveAsGroup && m_currentWaypoint != obj->getTeam()->getCurrentWaypoint()) {
		m_priorWaypoint = m_currentWaypoint;
		m_currentWaypoint = obj->getTeam()->getCurrentWaypoint();
		if (m_currentWaypoint == nullptr) {
			return STATE_SUCCESS;
		}
		computeGoal(false);
		if (getAdjustsDestination() && ai->isDoingGroundMovement()) {
			if (!TheAI->pathfinder()->adjustDestination(obj, ai->getPathfindLocoProps(), &m_goalPosition)) {
				if (m_currentWaypoint) {
// TheSuperHackers @info helmutbuhler 05/05/2025 This debug mutates the code to become CRC incompatible
#if defined(RTS_DEBUG) || !RETAIL_COMPATIBLE_CRC
					DEBUG_LOG(("Breaking out of follow waypoint path %s of %s",
					m_currentWaypoint->getName().str(), m_currentWaypoint->getPathLabel1().str()));
#endif
				}
				return STATE_FAILURE;
			}
		}
		ai->friend_startingMove();
		computePath();
		if (getAdjustsDestination()) {
			TheAI->pathfinder()->updateGoal(obj, &m_goalPosition, m_goalLayer);
		}
	}

	// do movement
	StateReturnType status = SageAIInternalMoveToState::update();

	// We may want to allow ourselves to bail out of this one early. In order to do this, we check and
	// see if we're moving as a group, and then if our team is owned by an AI Skirmish player.
	// If it is, then we compute the group centroid, and see if it is within some distance of the
	if (m_moveAsGroup) {
		if (obj->getControllingPlayer()->isSkirmishAIPlayer()) {
			Team *team = obj->getTeam();
			AIGroupPtr group = TheAI->createGroup();
#if RETAIL_COMPATIBLE_AIGROUP
			team->getTeamAsAIGroup(group);
#else
			team->getTeamAsAIGroup(group.Peek());
#endif

			Coord3D pos;
			group->getCenter(&pos);

			pos.x -= m_goalPosition.x;
			pos.y -= m_goalPosition.y;
			pos.z = 0;

			Int numInGroup = group->getCount();
			if (pos.length() <= (numInGroup * TheAI->getAiData()->m_skirmishGroupFudgeValue)) {
				// Consider ourselves close enough.
				status = STATE_SUCCESS;
			}
		}
	}

	// if move to has finished, move to next point on waypoint path
	if (status != STATE_CONTINUE)
	{
		m_currentWaypoint = getNextWaypoint();

		//LORENZEN ADDED LORENZEN ADDED LORENZEN ADDED
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( m_priorWaypoint )
			ai->setPriorWaypointID( m_priorWaypoint->getID() );
		if ( m_currentWaypoint )
			ai->setCurrentWaypointID( m_currentWaypoint->getID() );
		//LORENZEN ADDED LORENZEN ADDED LORENZEN ADDED



		// if there are no links from this waypoint, we're done
		if (m_currentWaypoint==nullptr)	{
			/// Trigger "end of waypoint path" scripts (jba)
			ai->setCompletedWaypoint(m_priorWaypoint);
			return STATE_SUCCESS;
		}
		if (m_moveAsGroup) {
			obj->getTeam()->setCurrentWaypoint(m_currentWaypoint);
		}

		computeGoal(false);
		if (getAdjustsDestination() && ai->isDoingGroundMovement()) {
			if (!TheAI->pathfinder()->adjustDestination(obj, ai->getPathfindLocoProps(), &m_goalPosition)) {
				if (m_currentWaypoint) {
// TheSuperHackers @info helmutbuhler 05/05/2025 This debug mutates the code to become CRC incompatible
#if defined(RTS_DEBUG) || !RETAIL_COMPATIBLE_CRC
					DEBUG_LOG(("Breaking out of follow waypoint path %s of %s",
					m_currentWaypoint->getName().str(), m_currentWaypoint->getPathLabel1().str()));
#endif
				}
				return STATE_FAILURE;
			}
		}
		ai->friend_startingMove();
		computePath();
		if (getAdjustsDestination()) {
			TheAI->pathfinder()->updateGoal(obj, &m_goalPosition, m_goalLayer);
		}

		return STATE_CONTINUE;
	}
	if (status != STATE_CONTINUE) {
		DEBUG_LOG(("Breaking out of follow waypoint path"));
	}
	return status;
}

//----------------------------------------------------------------------------------------------------------
void SageAIFollowWaypointPathExactState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIFollowWaypointPathExactState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	SageAIInternalMoveToState::xfer(xfer);
	UnsignedInt id = INVALID_WAYPOINT_ID;
	if (m_lastWaypoint) {
		id = m_lastWaypoint->getID();
	}
	xfer->xferUnsignedInt(&id);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_lastWaypoint = TheTerrainLogic->getWaypointByID(id);
	}
}

//----------------------------------------------------------------------------------------------------------
void SageAIFollowWaypointPathExactState::loadPostProcess()
{
	SageAIInternalMoveToState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 81ADD0: as 1.12; its goal is then the path's last point
StateReturnType SageAIFollowWaypointPathExactState::onEnter()
{
	const Waypoint *currentWaypoint = ((AIStateMachine *)getMachine())->getGoalWaypoint();
	AIUpdateInterface *ai = getMachineOwner()->getAI();

	if (currentWaypoint == nullptr) return STATE_FAILURE;

	getMachine()->setGoalPosition(currentWaypoint->getLocation());

	Coord2D groupOffset;
	groupOffset.x = groupOffset.y = 0;

	Object *obj = getMachineOwner();

	Real speed = FAST_AS_POSSIBLE;
	if (m_moveAsGroup) {
		AIGroup *group = ai->getGroup();
		if (group) {
			speed = group->getSpeed();
			Coord3D center;

			group->getCenter( &center );
			groupOffset.x = obj->getPosition()->x - center.x;
			groupOffset.y = obj->getPosition()->y - center.y;
		}
	}
	ai->setCanPathThroughUnits(true);
	setAdjustsDestination(false);
	// set initial movement goal
	StateReturnType ret = SageAIInternalMoveToState::onEnter();
	ai->setPathFromWaypoint(currentWaypoint, &groupOffset);
	m_lastWaypoint = currentWaypoint;
	ai->setCurLocomotorAllowInvalidPosition(true); // allow it to move off the map.

	//Kris: October 4, 2002 -- Commented out by guidance of John A.
	//			Artist couldn't load his map, and turned out that it was because
	//			there was a waypoint path that pointed to itself (2 point path).
	//			John said that this code only needs "a" point, not the "last" point.
	//while (m_lastWaypoint && m_lastWaypoint->getLink(0)) {
	//	m_lastWaypoint = m_lastWaypoint->getLink(0);
	//}
	ai->setDesiredSpeed(speed);

	return ret;
}

//----------------------------------------------------------------------------------------------------------
/// 80C520: as 1.12
void SageAIFollowWaypointPathExactState::onExit( StateExitType status )
{
	SageAIInternalMoveToState::onExit( status );

	// turn off precision-z-pos when we exit, just in case.
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (ai) {
		ai->setCompletedWaypoint(m_lastWaypoint);
		ai->setCanPathThroughUnits(false);
		ai->setCurLocomotorAllowInvalidPosition(false); // turn off allow it to move off the map.
	}
}

//----------------------------------------------------------------------------------------------------------
/// 80C570: as 1.12
StateReturnType SageAIFollowWaypointPathExactState::update()
{

	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (ai) ai->setCanPathThroughUnits(true);
	// do movement
	StateReturnType status = SageAIInternalMoveToState::update();

	return status;
}

//----------------------------------------------------------------------------------------------------------
SageAIAttackFollowWaypointPathState::SageAIAttackFollowWaypointPathState ( StateMachine *machine, Bool asGroup ) :
SageAIFollowWaypointPathState ( machine, asGroup, false )
{
#ifdef STATE_MACHINE_DEBUG
	setName("SageAIAttackFollowWaypointPathState");
#endif
	m_attackFollowMachine = newInstance(SageAIAttackMoveStateMachine)(getMachineOwner(), "AIAttackFollowMachine");
	m_attackFollowMachine->initDefaultState();
}

//----------------------------------------------------------------------------------------------------------
SageAIAttackFollowWaypointPathState::~SageAIAttackFollowWaypointPathState()
{
	deleteInstance(m_attackFollowMachine);
}

//----------------------------------------------------------------------------------------------------------
void SageAIAttackFollowWaypointPathState::crc( Xfer *xfer )
{
}

//----------------------------------------------------------------------------------------------------------
void SageAIAttackFollowWaypointPathState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
  SageAIFollowWaypointPathState::xfer( xfer );

	xfer->xferSnapshot(m_attackFollowMachine);
}

//----------------------------------------------------------------------------------------------------------
void SageAIAttackFollowWaypointPathState::loadPostProcess()
{
}

//----------------------------------------------------------------------------------------------------------
#ifdef STATE_MACHINE_DEBUG
AsciiString SageAIAttackFollowWaypointPathState::getName(  ) const
{
	AsciiString name = m_name;
	name.concat("/");
	if (m_attackFollowMachine) name.concat(m_attackFollowMachine->getCurrentStateName());
	else name.concat("*null m_attackFollowMachine");
	return name;
}
#endif

//----------------------------------------------------------------------------------------------------------
/// 81AF40: as 1.12
StateReturnType SageAIAttackFollowWaypointPathState::onEnter()
{
	m_attackFollowMachine->clear();
	m_attackFollowMachine->setState( AI_IDLE );

	return SageAIFollowWaypointPathState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
/// 8241F0: as 1.12
StateReturnType SageAIAttackFollowWaypointPathState::update()
{

	Object *owner = getMachineOwner();
	AIUpdateInterface *ai = owner->getAI();

	Bool forceRetargetThisFrame = false;
	Bool shouldRepathThisFrame = false;
	if (!m_attackFollowMachine->isInIdleState())
	{
		ai->setLocomotorGoalNone();
		owner->clearModelConditionState(MODELCONDITION_MOVING);
		m_attackFollowMachine->updateStateMachine();

		// if the machine is now idling, then we need to attempt to get a new target
		if (m_attackFollowMachine->isInIdleState())
		{
			forceRetargetThisFrame = true;
			shouldRepathThisFrame = true;
		}
		else
		{
			return STATE_CONTINUE;
		}
	}

	if (m_attackFollowMachine->isInIdleState())
	{
		// Check to see if we have created a crate we need to pick up.
		Object* crate = ai->checkForCrateToPickup();
		if (crate)
		{
			m_attackFollowMachine->setGoalObject(crate);
			m_attackFollowMachine->setState( AI_PICK_UP_CRATE );
			return STATE_CONTINUE;
		}

		Object* nextObjectToAttack;
		{

			nextObjectToAttack = ai->getNextMoodTarget( !forceRetargetThisFrame, false );
		}
		if (nextObjectToAttack != nullptr)
		{
			m_attackFollowMachine->setGoalObject(nextObjectToAttack);
			m_attackFollowMachine->setState( AI_ATTACK_OBJECT );
			shouldRepathThisFrame = false;	// we're about to drop out of this function, but this is semantic emphasis.

			// we don't want an update to take place 'till next frame.
			return STATE_CONTINUE;
		}
	}

	if (shouldRepathThisFrame)
	{
		// Update the goal waypoint if we've moved along the path.
		computeGoal(m_moveAsGroup);
		computePath();
	}

	return SageAIFollowWaypointPathState::update();
}

//----------------------------------------------------------------------------------------------------------
/// 80C660: as 1.12
void SageAIAttackFollowWaypointPathState::onExit( StateExitType status )
{
	m_attackFollowMachine->setState(AI_IDLE);
	SageAIFollowWaypointPathState::onExit(status);
}

//----------------------------------------------------------------------------------------------------------
void SageAIWanderState::crc( Xfer *xfer )
{
	SageAIFollowWaypointPathState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIWanderState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	SageAIFollowWaypointPathState::xfer(xfer);

	xfer->xferInt(&m_waitFrames);
	xfer->xferInt(&m_timer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIWanderState::loadPostProcess()
{
	SageAIFollowWaypointPathState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 81AF70: as 1.12 (its cells are 20 wide)
StateReturnType SageAIWanderState::onEnter()
{
	m_currentWaypoint = ((AIStateMachine *)getMachine())->getGoalWaypoint();

	AIUpdateInterface *ai = getMachineOwner()->getAI();
	m_priorWaypoint = nullptr;
	if (m_currentWaypoint == nullptr || ai==nullptr)
		return STATE_FAILURE;
	m_groupOffset.x = m_groupOffset.y = 0;
	if (ai->hasCurLocomotor() && ai->getCurLocomotorWanderWidthFactor() > 0.0f) {
		Int delta = REAL_TO_INT_FLOOR(ai->getCurLocomotorWanderWidthFactor()+0.5f);
		if (delta<1) delta = 1;
		m_groupOffset.x = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
		m_groupOffset.y = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
	}
	m_timer = 0;
	m_waitFrames = 10 + (getMachineOwner()->getID() & 0x7);
	// set initial movement goal
	computeGoal(false);
	StateReturnType ret = SageAIInternalMoveToState::onEnter();
	ai->setPathExtraDistance(calcExtraPathDistance());
	return ret;
}

//----------------------------------------------------------------------------------------------------------
/// 80C6B0: as 1.12; it also sets the model condition 147 WANDER
StateReturnType SageAIWanderState::update()
{
	// do movement
	Object *obj = getMachineOwner();
	StateReturnType status = SageAIInternalMoveToState::update();
	if (obj->isKindOf(KINDOF_CAN_BE_REPULSED)) {
		m_timer--;
		if (m_timer<0) {
			m_timer = m_waitFrames;
			Object* enemy = TheAI->findClosestRepulsor(getMachineOwner(), obj->getVisionRange());
			if (enemy) {
				return STATE_FAILURE;
			}
		}
	}
	// if move to has finished, move to next point on waypoint path
	if (status != STATE_CONTINUE)
	{
		AIUpdateInterface *ai = obj->getAI();

		m_currentWaypoint = getNextWaypoint();
		// if there are no links from this waypoint, we're done
		if (m_currentWaypoint == nullptr)	{
			/// Trigger "end of waypoint path" scripts (jba)
			ai->setCompletedWaypoint(m_priorWaypoint);

			return STATE_SUCCESS;
		}

		if (ai->hasCurLocomotor() && ai->getCurLocomotorWanderWidthFactor() > 0.0f) {
			Int delta = REAL_TO_INT_FLOOR(ai->getCurLocomotorWanderWidthFactor()+0.5f);
			if (delta<1) delta = 1;
			m_groupOffset.x = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
			m_groupOffset.y = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
		}
		computeGoal(false);
		computePath();
		return STATE_CONTINUE;
	}
	// Never leave this state until told to.
	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
/// 80C830: as 1.12; the condition off, the locomotor set back to 0
void SageAIWanderState::onExit( StateExitType status )
{
	SageAIFollowWaypointPathState::onExit( status );
}

//----------------------------------------------------------------------------------------------------------
void SageAIWanderInPlaceState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIWanderInPlaceState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	SageAIInternalMoveToState::xfer(xfer);

	xfer->xferCoord3D(&m_origin);
	xfer->xferInt(&m_waitFrames);
	xfer->xferInt(&m_timer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIWanderInPlaceState::loadPostProcess()
{
	SageAIInternalMoveToState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 81B0A0: as 1.12 (its cells are 20 wide)
StateReturnType SageAIWanderInPlaceState::onEnter()
{
	m_origin = *getMachineOwner()->getPosition();

	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (ai) {
		ai->chooseLocomotorSet(LOCOMOTORSET_WANDER);
	}

	Int delta = 3;
	if (ai->hasCurLocomotor()) {
		delta = REAL_TO_INT_FLOOR( (ai->getCurLocomotorWanderAboutPointRadius()/PATHFIND_CELL_SIZE_F) + 0.5f);
	}
	Coord3D offset;
	offset.x = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
	offset.y = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
	m_goalPosition = m_origin;
	m_goalPosition.x += offset.x;
	m_goalPosition.y += offset.y;
	m_timer = 0;
	m_waitFrames = 10 + (getMachineOwner()->getID() & 0x7);
	StateReturnType ret = SageAIInternalMoveToState::onEnter();
	return ret;
}

//----------------------------------------------------------------------------------------------------------
/// 81B1C0: as 1.12 (its cells are 20 wide)
StateReturnType SageAIWanderInPlaceState::update()
{
	// do movement
	StateReturnType status = SageAIInternalMoveToState::update();

	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (!ai) return STATE_FAILURE;
	if (obj->isKindOf(KINDOF_CAN_BE_REPULSED)) {
		m_timer--;
		if (m_timer<0) {
			m_timer = m_waitFrames;
			Object* enemy = TheAI->findClosestRepulsor(getMachineOwner(), obj->getVisionRange());
			if (enemy) {
				return STATE_FAILURE;
			}
		}
	}
	// if move to has finished, move to next point on waypoint path
	if (status != STATE_CONTINUE)
	{
		Int delta = 3;
		if (ai->hasCurLocomotor()) {
			delta = REAL_TO_INT_FLOOR( (ai->getCurLocomotorWanderAboutPointRadius()/PATHFIND_CELL_SIZE_F) + 0.5f);
		}
		Coord3D offset;
		offset.x = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
		offset.y = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
		m_goalPosition = m_origin;
		m_goalPosition.x += offset.x;
		m_goalPosition.y += offset.y;
		SageAIInternalMoveToState::onEnter();
		return STATE_CONTINUE;
	}
	// Never leave this state until told to.
	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
/// 80C8B0: as 1.12; the locomotor set back to 0
void SageAIWanderInPlaceState::onExit( StateExitType status )
{
	SageAIInternalMoveToState::onExit( status );
}

//----------------------------------------------------------------------------------------------------------
void SageAIPanicState::crc( Xfer *xfer )
{
	SageAIFollowWaypointPathState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIPanicState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	SageAIFollowWaypointPathState::xfer(xfer);

	xfer->xferInt(&m_waitFrames);
	xfer->xferInt(&m_timer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIPanicState::loadPostProcess()
{
	SageAIFollowWaypointPathState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 81B300: as 1.12 (its cells are 20 wide)
StateReturnType SageAIPanicState::onEnter()
{
	m_currentWaypoint = ((AIStateMachine *)getMachine())->getGoalWaypoint();

	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if (m_currentWaypoint == nullptr)
		return STATE_FAILURE;
	// set initial movement goal
	if (ai->hasCurLocomotor() && ai->getCurLocomotorWanderWidthFactor() > 0.0f) {
		Int delta = REAL_TO_INT_FLOOR(ai->getCurLocomotorWanderWidthFactor()+0.5f);
		if (delta<1) delta = 1;
		m_groupOffset.x = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
		m_groupOffset.y = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
	}
	computeGoal(false);
	StateReturnType ret = SageAIInternalMoveToState::onEnter();

	m_timer = 0;
	m_waitFrames = 10 + (getMachineOwner()->getID() & 0x7);
	// Update the extra path distance.   SageAIInternalMoveToState::onEnter resets it.
	ai->setPathExtraDistance(calcExtraPathDistance());
	if (obj)
	{
		obj->setModelConditionState(MODELCONDITION_PANICKING);
	}

	return ret;
}

//----------------------------------------------------------------------------------------------------------
/// 80C8F0: as 1.12 (its cells are 20 wide)
StateReturnType SageAIPanicState::update()
{
	// do movement
	StateReturnType status = SageAIInternalMoveToState::update();

	Object *obj = getMachineOwner();
	if (obj->isKindOf(KINDOF_CAN_BE_REPULSED)) {
		m_timer--;
		if (m_timer<0) {
			m_timer = m_waitFrames;
			Object* enemy = TheAI->findClosestRepulsor(getMachineOwner(), obj->getVisionRange());
			if (enemy) {
				return STATE_FAILURE;
			}
		}
	}

	// if move to has finished, move to next point on waypoint path
	if (status == STATE_SUCCESS)
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();

		m_currentWaypoint = getNextWaypoint();
		// if there are no links from this waypoint, we're done
		if (m_currentWaypoint == nullptr)	{
			/// Trigger "end of waypoint path" scripts (jba)
			ai->setCompletedWaypoint(m_priorWaypoint);

			return STATE_SUCCESS;
		}
		if (ai->hasCurLocomotor() && ai->getCurLocomotorWanderWidthFactor() > 0.0f) {
			Int delta = REAL_TO_INT_FLOOR(ai->getCurLocomotorWanderWidthFactor()+0.5f);
			if (delta<1) delta = 1;
			m_groupOffset.x = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
			m_groupOffset.y = GameLogicRandomValue(-delta, delta)*PATHFIND_CELL_SIZE_F;
		}
		computeGoal(false);
		computePath();
		return STATE_CONTINUE;
	}
	// Never leave this state until told to.
	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
/// 80CA30: as 1.12
void SageAIPanicState::onExit( StateExitType status )
{
	Object *obj = getMachineOwner();
	obj->clearModelConditionState(MODELCONDITION_PANICKING);
	SageAIInternalMoveToState::onExit( status );
}

//----------------------------------------------------------------------------------------------------------
void SageAIFollowPathState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIFollowPathState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	SageAIInternalMoveToState::xfer(xfer);

	xfer->xferInt(&m_index);
	xfer->xferBool(&m_adjustFinal);
	xfer->xferBool(&m_adjustFinalOverride);
}

//----------------------------------------------------------------------------------------------------------
void SageAIFollowPathState::loadPostProcess()
{
	SageAIInternalMoveToState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 81A090: as 1.12 but for the formation speed (none there) and the cell (20 there)
StateReturnType SageAIFollowPathState::onEnter()
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();

	m_index = 0;
	const Coord3D *pos = ai->friend_getGoalPathPosition( m_index );

	// OpenCNC (rules 4, F-21c corrected; R39-03 (d) / R39A-21, E3: t22d-2 995 / 996, t22c 1021 / 1024: the give-back's cmd 9 with
	// no point puts the root in 6 and it stays there till the next command; the path the unit had is driven to its end, then it
	// stands) 6 with an empty path: it goes on doing nothing, the AI's path and the locomotor's goal left as they are (STAND-IN:
	// 7F5BF0 not exported, E0). GGC_RA3_STORED_ONESLOT_OLD=1: failure, as before
	if (pos == nullptr && RA3AIUpdateInterface::ra3OneSlotOn() &&
	    static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_PATH)
		return STATE_CONTINUE;
	if (pos == nullptr)
		return ra3AttackFail(getMachineOwner(), __LINE__);

	// set initial movement goal
	m_goalPosition = *pos;
 	const Coord3D *nextPos = ai->friend_getGoalPathPosition( m_index+1 );
	m_adjustFinal = true;

	//Assign this value to the AIUpdateInterface so object's can access this value while
	//determine which waypoints to plot in the waypoint renderer.
	ai->friend_setCurrentGoalPathIndex( m_index );


 	// (OpenCNC S3-0) this state's number in its machine, as Generals' AIStateType
 	if (static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_EXITPRODUCTION_PATH) {
		ai->setCanPathThroughUnits(true);
		setAdjustsDestination(false);
		m_adjustFinal = true;
	}
	// OpenCNC (rules 4, G-17; 802610, E1) the exit path's 7 neutral (the miners' modes 9 / 10): status 93 IS_LEAVING_FACTORY on
	// as RA3UnitFollowPathState sets it (RA3FsmTable.cpp). GGC_RA3_LEAVING93_OLD=1: not
	if (static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_EXITPRODUCTION_PATH && RA3AIUpdateInterface::ra3Leaving93On())
		RA3WeaponStatuses::set(obj, "IS_LEAVING_FACTORY", TRUE);
	StateReturnType ret = SageAIInternalMoveToState::onEnter();
	if (obj->getFormationID() != NO_FORMATION_ID) {
		AIGroup *group = ai->getGroup();
		if (group) {
			Real speed = group->getSpeed();
			ai->setDesiredSpeed(speed);
		}
	}
 	if (nextPos)
	{
		Coord2D delta;
		delta.x = nextPos->x - pos->x;
		delta.y = nextPos->y - pos->y;
		Real offset = delta.length();
 		const Coord3D *followingPos = ai->friend_getGoalPathPosition( m_index+2 );
		if (followingPos) offset += 4*PATHFIND_CELL_SIZE_F;
		ai->setPathExtraDistance(offset);
		// We are in the middle of a path, so don't set the final goal location yet.
		setAdjustsDestination(false);
	}
	else
	{
		setAdjustsDestination(m_adjustFinal);
		ai->setPathExtraDistance(0);

		// urg. hacky. if we are a projectile on the last segment, turn on precise z-pos.
		if (obj->isKindOf(KINDOF_PROJECTILE))
		{
			if (ai)
				ai->setCurLocomotorUsePreciseZPos(true);
		}
	}
	return ret;
}

//----------------------------------------------------------------------------------------------------------
/// 80BA70: as 1.12
void SageAIFollowPathState::onExit( StateExitType status )
{
	// (rules 4, F-21c corrected) the empty 6 (onEnter) began no move: none ended here
	const AIUpdateInterface *ra3Ai = getMachineOwner()->getAI();
	if (!(m_index == 0 && ra3Ai && ra3Ai->friend_getGoalPathPosition( 0 ) == nullptr && RA3AIUpdateInterface::ra3OneSlotOn() &&
	      static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_PATH))
		SageAIInternalMoveToState::onExit( status );
	// OpenCNC (rules 4, M3 item 2): the speed cap goes (80BA70, the onExit of SageAIFollowPathState: state_defs.tsv, E2)
	RA3Push::onMoveStateExit( getMachineOwner() );
	// OpenCNC (rules 4, G-17; 802690 (746B00), E1) the neutral 7's end: status 93 off; what was kept meanwhile runs at the next
	// AI update (ra3LeftFactory). GGC_RA3_LEAVING93_OLD=1: not
	if (static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_EXITPRODUCTION_PATH && RA3AIUpdateInterface::ra3Leaving93On())
	{
		RA3WeaponStatuses::set(getMachineOwner(), "IS_LEAVING_FACTORY", FALSE);
		if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(getMachineOwner()))
			ra3Ai->ra3LeftFactory();
	}

	// turn off precision-z-pos when we exit, just in case.
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (!ai) return;
	ai->setCanPathThroughUnits(false);
	ai->setCurLocomotorUsePreciseZPos(false);

	//Assign this value to the AIUpdateInterface so object's can access this value while
	//determine which waypoints to plot in the waypoint renderer.
	ai->friend_setCurrentGoalPathIndex( -1 );
}

//----------------------------------------------------------------------------------------------------------
/// 80BB10: as 1.12 but for the cell (20 there)
StateReturnType SageAIFollowPathState::update()
{
	// (rules 4, F-21c corrected) entered with an empty path (onEnter): nothing to do till the next command (its goal path is
	// only changed by a new command, which leaves this state first)
	if (m_index == 0 && getMachineOwner()->getAI() && getMachineOwner()->getAI()->friend_getGoalPathPosition( 0 ) == nullptr &&
	    RA3AIUpdateInterface::ra3OneSlotOn() && static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_PATH)
		return STATE_CONTINUE;
	getMachine()->setGoalPosition(&m_goalPosition);
	// do movement
	StateReturnType status = SageAIInternalMoveToState::update();
	// if move to has finished, move to next point on path
	if (status == STATE_SUCCESS || status == STATE_FAILURE)
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if (status == STATE_FAILURE && m_retryCount>0) {
			// If we failed, & haven't reached retry limit, try again.  jba.
			m_retryCount--;
		}	else if (status == STATE_FAILURE && ai && RA3Pathfinder::ra3ExitRallyReachOn() &&
			static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_EXITPRODUCTION_PATH) {
			// OpenCNC (rules 4, Route 1 R1-4 12-19: EXIT_RALLY_REACH; E265-D3 / E265-IDA-3: 8026D0 + 802690, E2)
			// a failed leg exits 7 immediately with 9999 STATE_FAILURE (onExit clears 93 and ignoreObstacleID), never advancing to leg 2
			return STATE_FAILURE;
		}	else {
			++m_index;
			// OpenCNC (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1; R52TA-1: 84's 746B00 at each leg's end, E2 + E3) the
			// neutral 7 (the miners' modes 9 / 10): a leg done, status 93 off as RA3EndPathMoveState's (RA3FsmTable.cpp), also when
			// the leg failed for good (STAND-IN: the original's 84 is entered after a leg that succeeded; what a failed leg does is E0,
			// E265-D3). Red Alert 3's games of rules 4 only (ra3ExitLegEnded: ra3ExitLeg1On).
			// GGC_RA3_EXIT_LEG1_OLD=1: at this state's exit, as before
			if (RA3AIUpdateInterface::fromAI(ai) && static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_EXITPRODUCTION_PATH)
				RA3AIUpdateInterface::fromAI(ai)->ra3ExitLegEnded();
		}
		const Coord3D *pos = ai->friend_getGoalPathPosition( m_index );

		Bool tooClose=true;
		while (pos && tooClose) {
			Real dx = pos->x - obj->getPosition()->x;
			Real dy = pos->y - obj->getPosition()->y;
			tooClose = false;
			if (sqr(dx) + sqr(dy) < sqr(PATHFIND_CELL_SIZE_F)) {
				tooClose = true;
			}
			if (tooClose) {
				m_index++;
				pos = ai->friend_getGoalPathPosition(m_index);
			}
		}


		//Assign this value to the AIUpdateInterface so object's can access this value while
		//determine which waypoints to plot in the waypoint renderer.
		ai->friend_setCurrentGoalPathIndex( m_index );
		ai->ignoreObstacleID(INVALID_ID); // we have exited whatever object we are leaving, if any.  jba.
		if (pos == nullptr)
		{
			// reached the end of the path
			return ra3AttackDone(getMachineOwner(), __LINE__);
		}

		ai->friend_startingMove();
		// set next movement goal
		m_goalPosition = *pos;
 		const Coord3D *nextPos = ai->friend_getGoalPathPosition( m_index+1 );

 		if (nextPos)
		{
			Coord2D delta;
			delta.x = nextPos->x - pos->x;
			delta.y = nextPos->y - pos->y;
			Real offset = delta.length();
 			const Coord3D *followingPos = ai->friend_getGoalPathPosition( m_index+2 );
			if (followingPos) offset += 4*PATHFIND_CELL_SIZE_F;
			ai->setPathExtraDistance(offset);
			// We are in the middle of a path, so don't set the final goal location yet.
			setAdjustsDestination(false);
		}
		else
		{
			setAdjustsDestination(m_adjustFinal && (m_adjustFinalOverride || ai->isDoingGroundMovement()));
			if (getAdjustsDestination())
			{
				if (!TheAI->pathfinder()->adjustDestination(getMachineOwner(), ai->getPathfindLocoProps(), &m_goalPosition)) {
					return ra3AttackFail(getMachineOwner(), __LINE__);
				}
				TheAI->pathfinder()->updateGoal(getMachineOwner(), &m_goalPosition, TheTerrainLogic->getLayerForDestination(&m_goalPosition));
			}

			// urg. hacky. if we are a projectile on the last segment, turn on precise z-pos.
			if (obj->isKindOf(KINDOF_PROJECTILE))
			{
				if (ai && ai->getCurLocomotor())
					ai->getCurLocomotor()->setUsePreciseZPos(true);
			}
		}
		computePath();
		return STATE_CONTINUE;
	}

	return status;
}

//----------------------------------------------------------------------------------------------------------
void SageAIMoveAndEvacuateState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIMoveAndEvacuateState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	SageAIInternalMoveToState::xfer(xfer);

	xfer->xferCoord3D(&m_origin);
}

//----------------------------------------------------------------------------------------------------------
void SageAIMoveAndEvacuateState::loadPostProcess()
{
	SageAIInternalMoveToState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 81A910: as 1.12 but for the lock (none there)
StateReturnType SageAIMoveAndEvacuateState::onEnter()
{
	Object *obj = getMachineOwner();

	getMachine()->lock("SageAIMoveAndEvacuateState::onEnter");		// This state is not user interruptable.

	m_origin = *obj->getPosition();
	setAdjustsDestination(true);

	// if we have a goal object, move to it, otherwise move to goal position
	if (getMachine()->getGoalObject())
		m_goalPosition = *getMachine()->getGoalObject()->getPosition();
	else
		m_goalPosition = *getMachine()->getGoalPosition();
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
/// 830680
StateReturnType SageAIMoveAndEvacuateState::update()
{
	Object *obj = getMachine()->getOwner();
	if (obj->isEffectivelyDead())
	{
		return ra3AttackFail(getMachineOwner(), __LINE__);
	}

	// do movement
	StateReturnType status = SageAIInternalMoveToState::update();
	if (status != STATE_CONTINUE)
	{
		Object *obj = getMachineOwner();
		if (obj->isEffectivelyDead())
		{
			return ra3AttackFail(getMachineOwner(), __LINE__);
		}

		// OpenCNC (Red Alert 3, IDA round 18 C 18.9.2, E1: 830680): they are let out only when the move has succeeded
		// (Generals: whenever it has ended). The evacuation itself (privateEvacuate) orders them out of the container and
		// is done at once, as the original's 7EEB10. GGC_RA3_EVACUATE_OLD=1: as before
		const Bool s_evacuateOld = GGC_LOGIC_ENV("GGC_RA3_EVACUATE_OLD") && GGC_LOGIC_ENV("GGC_RA3_EVACUATE_OLD")[0] == '1';
		AIUpdateInterface *ai = obj->getAI();
		if (status == STATE_SUCCESS || !TheGlobalData->m_ra3Only || s_evacuateOld)
			ai->aiEvacuate(FALSE, CMD_FROM_AI);
		obj->getTeam()->setActive();
	}

	return status;
}

//----------------------------------------------------------------------------------------------------------
/// 80C080: as 1.12
void SageAIMoveAndEvacuateState::onExit( StateExitType status )
{
	getMachine()->unlock();
	getMachine()->setGoalPosition(&m_origin); // In case we follow with a SageAIMoveAndDeleteState.
	SageAIInternalMoveToState::onExit( status );
}

//----------------------------------------------------------------------------------------------------------
void SageAIMoveAndDeleteState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIMoveAndDeleteState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	SageAIInternalMoveToState::xfer(xfer);

	xfer->xferBool(&m_appendGoalPosition);
}

//----------------------------------------------------------------------------------------------------------
void SageAIMoveAndDeleteState::loadPostProcess()
{
	SageAIInternalMoveToState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 81AA70: as 1.12; it also sets the model conditions 143 MOVING and 151 RUNNING_OFF_MAP
StateReturnType SageAIMoveAndDeleteState::onEnter()
{
	setAdjustsDestination(false);
	getMachine()->lock("SageAIMoveAndDeleteState::onEnter");
	// if we have a goal object, move to it, otherwise move to goal position
	if (getMachine()->getGoalObject())
		m_goalPosition = *getMachine()->getGoalObject()->getPosition();
	else
		m_goalPosition = *getMachine()->getGoalPosition();
	m_appendGoalPosition = true; // We may be moving off the map.
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
/// 823E70: as 1.12
StateReturnType SageAIMoveAndDeleteState::update()
{
	Object *obj = getMachine()->getOwner();
	if (obj->isEffectivelyDead())
	{
		return STATE_FAILURE;
	}
	// do movement
	AIUpdateInterface *ai = obj->getAI();
	ai->setCurLocomotorAllowInvalidPosition(true);
	if (m_appendGoalPosition)
	{
		Path *thePath = ai->getPath();
		if (!ai->isWaitingForPath() && ai->getPath())
		{
			m_goalPosition.z = TheTerrainLogic->getGroundHeight(m_goalPosition.x, m_goalPosition.y);
			thePath->appendNode( &m_goalPosition, LAYER_GROUND);
			m_appendGoalPosition = false; // just did it.
		}
	}
	StateReturnType status = SageAIInternalMoveToState::update();
	if (status != STATE_CONTINUE)
	{
		Object *obj = getMachineOwner();
		TheGameLogic->destroyObject(obj);
	}
	return status;
}

//----------------------------------------------------------------------------------------------------------
/// 80D4D0: as 1.12
void SageAIMoveAndDeleteState::onExit( StateExitType status )
{
	getMachine()->unlock();
	SageAIInternalMoveToState::onExit( status );
}

//----------------------------------------------------------------------------------------------------------
/// 8805C0: as 1.12
StateReturnType SageAIWaitState::update()
{
			/// @todo srj -- find a way to sleep for a number of frames here, if possible
	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
/// 8082B0 / 801FF0: as 1.12; six slots there, and the model condition 67 ENGAGED goes too
StateReturnType SageAIDeadState::onEnter()
{
	Object *obj = getMachineOwner();

	// How can an object be null here? I don't think it actually can, but this check must be
	// here for a reason. - jkmcd
	if (obj)
	{
		ModelConditionFlags nonDyingStuff;
		nonDyingStuff.set(MODELCONDITION_USING_WEAPON_A);
		nonDyingStuff.set(MODELCONDITION_USING_WEAPON_B);
		nonDyingStuff.set(MODELCONDITION_USING_WEAPON_C);
		nonDyingStuff.set(MODELCONDITION_FIRING_A);
		nonDyingStuff.set(MODELCONDITION_FIRING_B);
		nonDyingStuff.set(MODELCONDITION_FIRING_C);
		nonDyingStuff.set(MODELCONDITION_BETWEEN_FIRING_SHOTS_A);
		nonDyingStuff.set(MODELCONDITION_BETWEEN_FIRING_SHOTS_B);
		nonDyingStuff.set(MODELCONDITION_BETWEEN_FIRING_SHOTS_C);
		nonDyingStuff.set(MODELCONDITION_RELOADING_A);
		nonDyingStuff.set(MODELCONDITION_RELOADING_B);
		nonDyingStuff.set(MODELCONDITION_RELOADING_C);
		nonDyingStuff.set(MODELCONDITION_PREATTACK_A);
		nonDyingStuff.set(MODELCONDITION_PREATTACK_B);
		nonDyingStuff.set(MODELCONDITION_PREATTACK_C);
#ifdef ALLOW_SURRENDER
		nonDyingStuff.set(MODELCONDITION_SURRENDER);
#endif
		nonDyingStuff.set(MODELCONDITION_MOVING);

		// dying objects are NEVER firing, surrendered, etc, so clear 'em all here.
		obj->clearAndSetModelConditionFlags(nonDyingStuff, MAKE_MODELCONDITION_MASK(MODELCONDITION_DYING));
		TheScriptEngine->notifyOfObjectCreationOrDestruction();
	}

	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
/// 7EE860: no slowing down of infantry there
StateReturnType SageAIDeadState::update()
{

	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();

	ai->setLocomotorGoalNone();

	// re-mark this every time, just in case our health miraculously heals from 0 to nonzero...
	obj->setEffectivelyDead(true);

	if (obj->isKindOf(KINDOF_INFANTRY))
	{
		PhysicsBehavior* phys = obj->getPhysics();
		if (phys)
		{
			// we want 'em to stop, but looks wonky if they stop dead in their tracks in onEnter.
			// this slows 'em down quickly
			const Real FACTOR = 0.8f;	// 0.8 ^ 30 == 0.012, so they slow to 4% of speed over 1 sec
			Real vel = phys->getVelocityMagnitude();
			phys->scrubVelocity2D(vel * FACTOR);
		}
	}

	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
/// 8020F0: as 1.12
void SageAIDeadState::onExit( StateExitType status )
{
	Object *obj = getMachineOwner();
	obj->clearModelConditionState(MODELCONDITION_DYING);
}

//----------------------------------------------------------------------------------------------------------
void SageAIEnterState::crc( Xfer *xfer )
{
	SageAIInternalMoveToState::crc(xfer);
}

//----------------------------------------------------------------------------------------------------------
void SageAIEnterState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	SageAIInternalMoveToState::xfer(xfer);

	xfer->xferObjectID(&m_entryToClear);
}

//----------------------------------------------------------------------------------------------------------
void SageAIEnterState::loadPostProcess()
{
	SageAIInternalMoveToState::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
/// 81B9B0: as 1.12 but for the goal point (the container's vt+324 there)
StateReturnType SageAIEnterState::onEnter()
{
	m_entryToClear = INVALID_ID;

	Object* obj = getMachineOwner();
	Object* goal = getMachineGoalObject();
	if (goal)
	{
		if( !TheActionManager->canEnterObject( obj, goal, obj->getAI()->getLastCommandSource(), CHECK_CAPACITY ) )
			return STATE_FAILURE;

		m_goalPosition = *goal->getPosition();

		ContainModuleInterface* contain = goal->getContainFor(obj, TRUE);
		if (contain)
		{
			contain->onObjectWantsToEnterOrExit(obj, WANTS_TO_ENTER);
			m_entryToClear = goal->getID();
		}
	}
	else
	{
		return STATE_FAILURE;
	}

	// tell the pathfinder to ignore the enterable object
	AIUpdateInterface *ai = obj->getAI();
	ai->ignoreObstacle( getMachineGoalObject() );
	ai->setCurLocomotorAllowInvalidPosition(true);
	setAdjustsDestination(false);
	return SageAIInternalMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
/// 824D40: as 1.12
void SageAIEnterState::onExit( StateExitType status )
{
	Object* obj = getMachineOwner();
	SageAIInternalMoveToState::onExit( status );

	// tell the pathfinder to stop ignoring the object
	AIUpdateInterface *ai = obj->getAI();
	if (ai)
	{

		ai->ignoreObstacle( nullptr );
		ai->setCurLocomotorAllowInvalidPosition(false);
	}

	// use this, rather than getMachineGoalObject, in case the goal
	// is killed while we were waiting...
	if (m_entryToClear != INVALID_ID)
	{
		Object* goal = TheGameLogic->findObjectByID(m_entryToClear);
		if (goal)
		{
			ContainModuleInterface* contain = goal->getContainFor(obj);
			if (contain)
			{
				contain->onObjectWantsToEnterOrExit(obj, WANTS_NEITHER);
			}
		}
	}
}

//----------------------------------------------------------------------------------------------------------
/// 830760
StateReturnType SageAIEnterState::update()
{

	// update the goal position to coincide with the GoalObject
	Object* obj = getMachineOwner();
	Object* goal = getMachineGoalObject();
	if (goal)
	{
		// if our goal is contained by something else, give up. this is for the following bug:
		// -- tell some rangers to enter a humvee
		// -- tell the humvee to enter a chinook
		// -- fly the chinook around; the rangers follow the chinook like dopes
		// this just bails in this case. (srj)
		if (goal->getContainedBy() != nullptr && goal->isAboveTerrain() && !obj->isAboveTerrain())
		{
			return STATE_FAILURE;
		}

		m_goalPosition = *goal->getPosition();
		obj->getAI()->friend_setGoalObject(goal);
		if (!TheActionManager->canEnterObject(obj, goal, obj->getAI()->getLastCommandSource(), CHECK_CAPACITY))
		{
			/*
				special-case: if it's an enemy, try attacking it instead. this is to address this bug: (srj)

				Bug: Units stop instead of attacking if building they were trying to garrison is taken by enemy units first.

				1. any game/any faction
				2. build infantry units that can garrison neutral buildings
				3. have infantry  units garrison a neutral building, before they garrison the building have some enemy units garrison it first.

				Expected result: Based on test plan: Instead of just stopping when enemy units garrison building first, they should continue and attack the building.
			*/
			if( obj->getRelationship(goal) == ENEMIES && obj->getAI() )
			{
				CanAttackResult result = TheActionManager->getCanAttackObject(obj, goal, obj->getAI()->getLastCommandSource(), ATTACK_NEW_TARGET);
				if( result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING )
				{
	 				obj->getAI()->aiAttackObject(goal, NO_MAX_SHOTS_LIMIT, obj->getAI()->getLastCommandSource());
					// weird but true. return state_continue, because if we're here, we're actually an attack state
					// since we just changed the state, it doesn't really matter what we return here.
					return STATE_CONTINUE;
				}
				return STATE_FAILURE;
			}
			return STATE_FAILURE;
		}

		// If we are held, then we must have entered the goal.
		if( getMachineOwner()->isDisabledByType( DISABLED_HELD ) )
		{
			return STATE_SUCCESS;
		}
	}
	else
	{
		return STATE_FAILURE;
	}

	StateReturnType code = SageAIInternalMoveToState::update();

	// if it's airborne, wait for it to land
#if RETAIL_COMPATIBLE_CRC
	if (code == STATE_SUCCESS && goal->isAboveTerrain() && !obj->isAboveTerrain())
#else
	// TheSuperHackers @bugfix Stubbjax 05/11/2025 Check for vertical overlap when entering containers.
	// This prevents levitating or airborne units from entering containers they are not actually touching.
	if (code == STATE_SUCCESS && !hasVerticalOverlap(goal, obj))
#endif
	{
		code = STATE_CONTINUE;
	}

	if (code == STATE_SUCCESS)
	{
		// Make sure we entered the container.
		// srj sez: I don't think we want to restrict this to HELD items. See the intro of GLA02.map
		// for an example of guys-off-the-border-but-not-held who need this check.
		//if( obj->isDisabledByType( DISABLED_HELD ) )
		{
			if (goal)
			{
				// we didn't enter.  See if we're close.
				Real dx = (obj->getPosition()->x - goal->getPosition()->x);
				Real dy = (obj->getPosition()->y - goal->getPosition()->y);
				Real radius = goal->getGeometryInfo().getMinorRadius();
				if (goal->getGeometryInfo().getGeomType()!=GEOMETRY_BOX) {
					radius = goal->getGeometryInfo().getMajorRadius();
				}
				const char *twinVehOld = GGC_LOGIC_ENV("GGC_RA3_TWINBLADE_VEHICLE_OLD");
				const Bool ra3Enter = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
					!(twinVehOld != nullptr && twinVehOld[0] == '1');
				if (ra3Enter)
					radius += obj->getGeometryInfo().getBoundingCircleRadius() + 5.0f;
				Bool closeEnough = dx*dx+dy*dy < sqr(radius);
				if (closeEnough) {
					static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
					const Bool goalAirborne = ra3Enter && goal->isKindOf( KINDOF_AIRCRAFT ) &&
						!(parked >= 0 && RA3WeaponStatuses::isOn( goal, parked )) &&
						(goal->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) || goal->isSignificantlyAboveTerrain());
					if (!goalAirborne)
					{
						// Grab the container and force ourselves into it.
						// This case is primarily to handle transports on the map border for scripted setup.
						// The partition manager doesn't generate collisions in the border area, so we have to
						// add ourselves.  jba.
						ContainModuleInterface* contain = goal->getContainFor(obj, ra3Enter ? TRUE : FALSE);
						if (contain)
						{
							contain->addToContain(obj);
						}
					}
				}
			}
		}
	}

	return code;
}

//----------------------------------------------------------------------------------------------------------
void SageAIExitState::crc( Xfer *xfer )
{
}

//----------------------------------------------------------------------------------------------------------
void SageAIExitState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	xfer->xferObjectID(&m_entryToClear);
}

//----------------------------------------------------------------------------------------------------------
void SageAIExitState::loadPostProcess()
{
}

//----------------------------------------------------------------------------------------------------------
/// 7F1580: as 1.12
StateReturnType SageAIExitState::onEnter()
{
	m_entryToClear = INVALID_ID;

	Object* obj = getMachineOwner();
	Object* goal = getMachineGoalObject();
	if (goal)
	{
		ContainModuleInterface* contain = goal->findContainingModule(obj);
		if (contain)
		{
			contain->onObjectWantsToEnterOrExit(obj, WANTS_TO_EXIT);
			m_entryToClear = goal->getID();
		}
		return STATE_CONTINUE;
	}
	else
	{
		return STATE_FAILURE;
	}
}

//----------------------------------------------------------------------------------------------------------
/// 7F15D0: as 1.12
StateReturnType SageAIExitState::update()
{

	// update the goal position to coincide with the GoalObject
	Object* obj = getMachineOwner();
	Object* goal = getMachineGoalObject();
	if (goal)
	{
		AIUpdateInterface* goalAI = goal->getAI();
		if (goalAI && goalAI->getAiFreeToExit(obj) == WAIT_TO_EXIT)
			return STATE_CONTINUE;

		DEBUG_ASSERTCRASH(obj, ("obj must not be null here"));

		//GS.  The goal of unified ExitInterfaces dies a horrible death.  I can't ask Object for the exit,
		// as removeFromContain is only in the Contain type.  I'm splitting the names in shame.
		ContainModuleInterface* goalContain = goal->findContainingModule(obj);
		ExitInterface* goalExitInterface = goalContain ? goalContain->getContainExitInterface() : nullptr;
		if( goalExitInterface == nullptr )
			return STATE_FAILURE;

#if !RETAIL_COMPATIBLE_CRC
		// TheSuperHackers @bugfix Stubbjax 03/05/2026 Stop trying to exit if the container is dead, as we are already ejected.
		if (goal->isEffectivelyDead())
			return STATE_FAILURE;
#endif

		if( goalExitInterface->isExitBusy() )
			return STATE_CONTINUE;// Just wait a sec.

		ExitDoorType exitDoor = goalExitInterface ? goalExitInterface->reserveDoorForExit(obj->getTemplate(), obj) : DOOR_NONE_NEEDED;
		if (exitDoor == DOOR_NONE_AVAILABLE)
			return STATE_FAILURE;

		goalExitInterface->exitObjectViaDoor(obj, exitDoor);
		if( getMachine()->getCurrentStateID() != getID() )
			return STATE_CONTINUE;// Not success, because exitViaDoor has changed us to FollowPath, and if we say Success, our machine will think FollowPath succeeded
		else
			return STATE_SUCCESS;
	}
	else
	{
		return STATE_FAILURE;
	}
}

//----------------------------------------------------------------------------------------------------------
/// 824F20: as 1.12; the machine's goal object cleared there
void SageAIExitState::onExit( StateExitType status )
{
	Object* obj = getMachineOwner();

	// use this, rather than getMachineGoalObject, in case the goal
	// is killed while we were waiting...
	if (m_entryToClear != INVALID_ID)
	{
		Object* goal = TheGameLogic->findObjectByID(m_entryToClear);
		if (goal)
		{
			ContainModuleInterface* contain = goal->findContainingModule(obj);
			if (contain)
			{
				contain->onObjectWantsToEnterOrExit(obj, WANTS_NEITHER);
			}
		}
	}
}

//----------------------------------------------------------------------------------------------------------
void SageAIFaceState::crc( Xfer *xfer )
{
}

//----------------------------------------------------------------------------------------------------------
void SageAIFaceState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	xfer->xferBool(&m_canTurnInPlace);
}

//----------------------------------------------------------------------------------------------------------
void SageAIFaceState::loadPostProcess()
{
	// empty.  jba.
}

//----------------------------------------------------------------------------------------------------------
/// 7F1D40: as 1.12
StateReturnType SageAIFaceState::onEnter()
{
	Object* source = getMachineOwner();

	AIUpdateInterface* ai = source->getAI();
	m_canTurnInPlace = ai->hasCurLocomotor() ? ai->getCurLocomotorMinSpeed() == 0.0f : false;

	Object* target = getMachineGoalObject();
	if (m_obj && target == nullptr )
	{
		// Nothing to face...
		return STATE_FAILURE;
	}

	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
/// 5B8550: nothing: as 1.12
void SageAIFaceState::onExit( StateExitType status )
{
}

//----------------------------------------------------------------------------------------------------------
/// 830B40: as 1.12
StateReturnType SageAIFaceState::update()
{

	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();

	const Coord3D* pos = getMachineGoalPosition();
	if (m_obj)
	{
		Object *target = getMachineGoalObject();
		if (!target)
		{
			// Nothing to face.
			return STATE_FAILURE;
		}
		pos = target->getPosition();
	}
	Real relAngle = ThePartitionManager->getRelativeAngle2D( obj, pos );

	const Real REL_THRESH = 0.035f;	// about 2 degrees. (getRelativeAngle2D is current only accurate to about 1.25 degrees)
	if( fabs( relAngle ) < REL_THRESH )
	{
		return STATE_SUCCESS;
	}

	// turnDelta = yawRate()	NO, do not get this, it is not useful. (srj)

	if (m_canTurnInPlace)
	{
		Real desiredAngle = obj->getOrientation() + relAngle;
		ai->setLocomotorGoalOrientation( desiredAngle );
	}
	else
	{
		ai->setLocomotorGoalPositionExplicit(*pos);
	}

	return STATE_CONTINUE;
}
