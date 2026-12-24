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


//----------------------------------------------------------------------------------------------------------
/**
 * Change the temporary state of the machine, and number of frames limit.th
 */
StateReturnType AIStateMachine::setTemporaryStateSage( StateID newStateID, Int frameLimitCoount )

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

StateReturnType AIIdleState::onEnterSage()
{
	USE_PERF_TIMER(AIIdleState)
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();

	// We could possibly not have ai here if we were constructed this frame. Strange but true. :-<
	if (ai)
		ai->resetNextMoodCheckTime();

	m_inited = true;

	// reset the idle countdown so that we don't do expensive checks too often,
	// randomized so we avoid spikes
	// OpenCNC (rules 4): Red Alert 3's native idle (RA3UnitIdleState) draws nothing on enter (7EEE50): offset 0
	// (E131 12-01, RI-8) nor Generals' under rules 4 (ra3IdleEnterNoDraw above)
	m_initialSleepOffset = (m_noEnterDraw || ra3IdleEnterNoDraw()) ? 0 : (UnsignedShort)GameLogicRandomValue(0, IDLE_COUNTDOWN_DELAY);

	// never sleep at the start, since we have to do checkGoalPos first time thru
	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------
void AIIdleState::doInitIdleStateSage()
{
	// Only do it once, but do it in the update cause onEnter for idle is called during object creation.  jba.

	if (!m_inited)
		return;

	m_inited = false;

	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	Bool ultraAccurate = ai->isCurLocomotorUltraAccurate();
#define NO_STOP_AND_SLIDE
	if (ai->isIdle() && ai->isDoingGroundMovement())
	{
		/*

			You may be asking yourself, "If I'm in an idle state, how can I be doing ground movement?"

			answer from jba:

			If a unit is moving, and you hit stop, it forces it into the idle state.
			Depending where it is, it may be between pathfind grids.
			This is a bad thing.
			So it "cheat moves", to the nearest grid.
			Also, for locos the "close enough" distance is 1 or so.
			So it moves the rest of the way to it's goal location by cheating.

		*/
		// Update the goal.
		Coord3D goalPos = *obj->getPosition();
		// but only if we have a valid position.
		if (goalPos.x || goalPos.y || goalPos.z)
		{
			TheAI->pathfinder()->updateGoal(obj, &goalPos, obj->getLayer());
			if (!ultraAccurate && TheAI->pathfinder()->goalPosition(obj, &goalPos))
			{
				if (TheGameLogic->getFrame()<=1) {
					obj->setPosition(&goalPos);
				} else {
#ifdef STOP_AND_SLIDE
					ai->setFinalPosition(&goalPos);
#endif
				}
				TheAI->pathfinder()->updateGoal(obj, &goalPos, obj->getLayer());
			}
		}
	}

	// OpenCNC (rules 4, E187 12-07, the damage package: NBM-6; 7EEE50 -> 6FB400, E2: Red Alert 3's native idle enters without touching
	// the locomotor goal AI +0x224) a turn a HitReactionBehavior asked for (the conscript's GoIdleWhenDamaged, then its turn) is kept
	// (RA3WeaponStatuses::ra3HitKeepsTurn). GGC_RA3_HIT_REACTION_OLD=1: cleared, as before
	if (!RA3HitReactionBehavior::ra3HitKeepsTurn(obj))
		ai->setLocomotorGoalNone();
	ai->setCurrentVictim(nullptr);
}

//----------------------------------------------------------------------------------------------
/**
 * Just sit there.
 */
StateReturnType AIIdleState::updateSage()
{
	USE_PERF_TIMER(AIIdleState)

	doInitIdleState();

	UnsignedInt timeToSleep = IDLE_COUNTDOWN_DELAY + m_initialSleepOffset;
	UnsignedInt oldSleepOffset = m_initialSleepOffset;
	m_initialSleepOffset = 0;

	// This state is used internally some places, so we don't necessarily want to be looking for targets
	// Places that use AI_IDLE internally should set this to false in the constructor. jkmcd
	if ( m_shouldLookForTargets && !getMachine()->isLocked() )
	{
		// if we are here, it's time to check again
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();

		// do repulsor logic
		if (obj->isKindOf(KINDOF_CAN_BE_REPULSED) && ai->isIdle())
		{
			Object* enemy = TheAI->findClosestRepulsor(obj, obj->getVisionRange());
			if (enemy)
			{
				getMachine()->setState(AI_MOVE_AWAY_FROM_REPULSORS);
				// since we just changed the state, it doesn't really matter what we return here.
				return STATE_CONTINUE;
			}
		}

		// OpenCNC (rules 4, S-B4; r35 R35-02 (8), pf28.c 830470 AI_idleStep, E1: 71B320 cmd 1 (the crate), 572280 cmd 11 /
		// 572310 cmd 12 (the mood target), source 2, b = 1: all through 787500) this state's commands go through the
		// repeated-command filter (RA3AIUpdateInterface::ra3DupDrops). STAND-IN: 572310 (cmd 12 when Flag_bitOrSlot, E0) not
		// ours: 11 always; our GUARD branch's guard-retaliate (54, R5.7: no such command in the original) taken as the 11.
		// GGC_RA3_DUPCMD_MOD_IDLE_OLD=1 (DEBUG) or GGC_RA3_DUPCMD_MODULES_OLD=1: not
		RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( RA3Pathfinder::ra3Rules4Game() &&
			RA3AIUpdateInterface::ra3DupModuleOn( "GGC_RA3_DUPCMD_MOD_IDLE_OLD" ) );

		// Check to see if we have created a crate we need to pick up.
		Object* crate = ai->checkForCrateToPickup();
		if (crate)
		{
			ai->aiMoveToObject(crate, CMD_FROM_AI);
			// since we just changed the state, it doesn't really matter what we return here.
			return STATE_CONTINUE;
		}


		if (! obj->isDisabledByType( DISABLED_PARALYZED ) &&
				! obj->isDisabledByType( DISABLED_UNMANNED ) &&
				! obj->isDisabledByType( DISABLED_EMP ) &&
				! obj->isDisabledByType( DISABLED_SUBDUED ) &&
				! obj->isDisabledByType( DISABLED_HACKED ) )
		{
			// mood targeting
			UnsignedInt moodAdjust = ai->getMoodMatrixActionAdjustment(MM_Action_Idle);
			if ((moodAdjust & MAA_Affect_Range_IgnoreAll) == 0)
			{
				// If we're supposed to attack based on mood, etc, then we will do so.
				Object* enemy = ai->getNextMoodTarget( true, true );
				if (enemy)
				{
					// OpenCNC (Red Alert 3, R5.7): on the GUARD stance a unit goes after it only a little way and comes
					// back: the engine's guard-retaliate, around where it stood (AIUpdateInterface::setRA3Stance)
					// (R5.8: not from inside a transport or building: it fires from there)
					if (TheGlobalData->m_ra3Only && ai->getUnitStance() == AIUpdateInterface::UNIT_STANCE_GUARD &&
							!obj->isKindOf(KINDOF_IMMOBILE) && !obj->getContainedBy())
						ai->aiGuardRetaliate(enemy, obj->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					else
	 				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					// weird but true. return state_continue, because if we're here, we're actually an attack state
					// since we just changed the state, it doesn't really matter what we return here.
					return STATE_CONTINUE;
				}
			}
		}

		UnsignedInt now = TheGameLogic->getFrame();
		UnsignedInt nextMoodCheckTime = ai->getNextMoodCheckTime();
		if (nextMoodCheckTime > now)
		{
			// if we need to look for targets, might need to sleep less.
			UnsignedInt moodSleep = nextMoodCheckTime - now;
			if (moodSleep < timeToSleep)
			{
				timeToSleep = moodSleep;
				// if we do this, save the random sleep offset for next time.
				m_initialSleepOffset = oldSleepOffset;
			}
		}
	}

	return STATE_SLEEP(timeToSleep);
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

/**
 * We are initiating a moveTo action.
 * Pathfind from m_goalPosition to goal.
 */
StateReturnType AIInternalMoveToState::onEnterSage()
{
	m_ambientPlayingHandle = AHSV_Error;
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	m_waitingForPath = ai->isWaitingForPath();

	if( obj->testStatus( OBJECT_STATUS_IMMOBILE ) || ra3MoveBlocked( obj ) )
	{
		return STATE_FAILURE;
	}

	if (ai->hasCurLocomotor()) {
		ai->startCurLocomotorMove();
		RA3Mover::ra3StartMove( obj );	// (E181 12-07, the aircraft move package: 6FAA30 also drops a HOVER flier's h0, R48A 5-3)
		if (ai->isCurLocomotorUltraAccurate())
		{
			setAdjustsDestination(false); // if we're being ultra accurate, we can't adjust the destination. jba.
		}
	}
	m_tryOneMoreRepath = true;  // We may try one more repath after the first one is finished.
	ai->friend_startingMove();

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics && physics->isMotive()) {
		// If we were already moving, go immediately to the animation.
		// This is so if you redirect a moving infantry or other animated model, he doesn't
		// pop into idle for 1 frame.  jba.
		//Determine if we are on a cliff cell... if so, use the climbing model condition
		//instead of moving.
		Int cellX = REAL_TO_INT( obj->getPosition()->x / PATHFIND_CELL_SIZE );
		Int cellY = REAL_TO_INT( obj->getPosition()->y / PATHFIND_CELL_SIZE );

		PathfindCell* cell = TheAI->pathfinder()->getCell( obj->getLayer(), cellX, cellY );
		ModelConditionFlagType modelConditionFlag = (cell && cell->getType() != PathfindCell::CELL_CLIFF) ? MODELCONDITION_MOVING : MODELCONDITION_CLIMBING;
		obj->setModelConditionState( modelConditionFlag );
	}
	// This is a classic January 2 type of hack
	// Since the worker can go into its attack modelcondition in AIAttack::OnEnter(),
	// it needs to get its moving modelcondition set timely enough to trigger a transition
	// from conditionX into ATTACKING|MOVING... Thanks for reading, MLorenzen,  Jan 2, 2003
	else if ( obj->isKindOf( KINDOF_DOZER ) && obj->isKindOf( KINDOF_HARVESTER ) )
		obj->setModelConditionState( MODELCONDITION_MOVING );



	if( getAdjustsDestination() && !obj->testStatus( OBJECT_STATUS_RIDER8 ) )
	{
		// OpenCNC (rules 4, IDA round 23 23.2.4, E1: 817C90, the original's AIInternalMoveToState enter: AI_moveTo,
		// AI_moveAside (the give-way), AI_tighten, AI_panic...) Red Alert 3's goal adjust: 690F20, the nearest cell where the
		// goal may be, else 6ACF10 (RA3Pathfinder::adjustGoalNearestRA3 / adjustGoalRA3v23); GGC_RA3_GOAL_ADJUST23_OLD=1:
		// Generals' spiral, as before
		if (RA3Push::goalAdjust23(obj))
		{
			if (!RA3Pathfinder::get()->adjustGoalNearestRA3(obj, ai->getPathfindLocoProps(), &m_goalPosition))
				RA3Pathfinder::get()->adjustGoalRA3v23(obj, &m_goalPosition);
		}
		else if (!TheAI->pathfinder()->adjustDestination(obj, ai->getPathfindLocoProps(), &m_goalPosition))
		{
			TheAI->pathfinder()->snapClosestGoalPosition(obj, &m_goalPosition);
		}
		TheAI->pathfinder()->updateGoal(obj, &m_goalPosition, TheTerrainLogic->getLayerForDestination(&m_goalPosition));
	}

	// request a path to the destination
	if (!computePath())
	{
		ai->friend_endingMove();
		return STATE_FAILURE;
	}

	// Target to stop at the end of this path.
	// This value will be overridden by the FollowWaypoint ai state.
	ai->setPathExtraDistance(0);
	ai->setDesiredSpeed( FAST_AS_POSSIBLE );

	startMoveSound();
	return STATE_CONTINUE;
}

/**
 * Start playing the object's move sound.
 */
void AIInternalMoveToState::startMoveSoundSage()
{
	Object *obj = getMachineOwner();
	const BodyModuleInterface *objBody = obj->getBodyModule();
	// OpenCNC (Red Alert 3, R5.12): only its start sound (damaged or not), the one for the model's conditions now
	// (RA3SoundSelectorClientUpdate: the Riptide's on the water); its move loop is a RA3AudioLoopClientUpdate of its
	// own (while MOVING). Sounds only
	if (TheGlobalData->m_ra3Only)
	{
		const AudioEventRTS *start = nullptr;
		if (objBody && IS_CONDITION_WORSE(objBody->getDamageState(), BODY_DAMAGED))
			start = RA3SoundSelectorClientUpdate::find(obj, "SoundMoveStartDamaged");
		if (!start)
			start = RA3SoundSelectorClientUpdate::find(obj, "SoundMoveStart");
		if (start)
		{
			AudioEventRTS sound(*start);
			sound.setObjectID(obj->getID());
			TheAudio->addAudioEvent(&sound);
		}
		return;
	}
	if (objBody && IS_CONDITION_WORSE(objBody->getDamageState(), BODY_DAMAGED))
	{
		AudioEventRTS soundEventMoveDamaged = *obj->getTemplate()->getSoundMoveStartDamaged();
		if (!soundEventMoveDamaged.getEventName().isEmpty())
		{
			soundEventMoveDamaged.setObjectID(obj->getID());
			TheAudio->addAudioEvent( &soundEventMoveDamaged );
		}
		else
		{
			soundEventMoveDamaged = *obj->getTemplate()->getSoundMoveLoopDamaged();
			if (!soundEventMoveDamaged.getEventName().isEmpty())
			{
				soundEventMoveDamaged.setObjectID(obj->getID());
				m_ambientPlayingHandle = TheAudio->addAudioEvent( &soundEventMoveDamaged );
			}
		}
	}
	else
	{
		AudioEventRTS soundEventMove = *obj->getTemplate()->getSoundMoveStart();
		soundEventMove.setObjectID(obj->getID());

		if (!soundEventMove.getEventName().isEmpty())
		{
			TheAudio->addAudioEvent( &soundEventMove );
		}
		else
		{
			soundEventMove = *obj->getTemplate()->getSoundMoveLoop();
			soundEventMove.setObjectID(obj->getID());
			if (!soundEventMove.getEventName().isEmpty())
			{
				m_ambientPlayingHandle = TheAudio->addAudioEvent( &soundEventMove );
			}
		}
	}

}

/**
 * We are leaving the moveTo state.
 */
void AIInternalMoveToState::onExitSage( StateExitType status )
{
	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();

	// stop ambient sound associated with movement
	TheAudio->removeAudioEvent( m_ambientPlayingHandle );

 	// If this onExit is the result of the state machine being deleted, then there is no AI.
	// (This is why destructors should not do game logic)
	if (ai) {
		// OpenCNC (rules 4, S-F SM-09; DEFERRED 173) AI392 cleared as this state (or a subclass: AIFollowPathState,
		// AIFollowWaypointPathState, AIWanderState, AIPanicState, the contact approach) ends, so that the next Red Alert 3
		// move's arrival test (7F6940) does not read it. STAND-IN: the original's writers clear it in their own cleanup
		// (7F5C30), ours in this shared onExit for every subclass. GGC_RA3_ARRIVE_EXTRA_OLD=1: kept, as before
		if ( RA3Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV("GGC_RA3_ARRIVE_EXTRA_OLD") && GGC_LOGIC_ENV("GGC_RA3_ARRIVE_EXTRA_OLD")[0] == '1' ) )
			ai->setPathExtraDistance( 0 );
		ai->friend_endingMove();
		// OpenCNC (rules 4, R40D-6; 808370 / 80BA70, E1: the original's cleanup drops no path) the path stays past the move's
		// end (AIUpdateInterface::update keeps it; GGC_RA3_MOVEEND_KEEPPATH_OLD=1: dropped there, as before)
		if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai))
			ra3Ai->ra3SetMoveEndKeep( TRUE );
		DEBUG_ASSERTLOG(obj->getTeam(), ("AIInternalMoveToState::onExit obj has null team."));
		if (obj->getTeam() && ai->isDoingGroundMovement() && ai->hasCurLocomotor() &&
								ai->isCurLocomotorUltraAccurate()) {
			Real dx = m_goalPosition.x-obj->getPosition()->x;
			Real dy = m_goalPosition.y-obj->getPosition()->y;
			if (dx*dx+dy*dy<PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F)
			{
				// We are doing accurate ground movement, so make sure we end exactly at the goal.
				ai->setFinalPosition(&m_goalPosition);
			}
		}
	}
}

/**
 * Execute the moveTo behavior towards GoalPosition.
 */

StateReturnType AIInternalMoveToState::updateSage()
{

	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();

	//Kris: 7/01/03 (Temporary debug hook for units not being able to leave maps)
	Bool blah = FALSE;
	if( getMachineOwner()->testStatus( OBJECT_STATUS_RIDER8 ) )
	{
		blah = TRUE;
	}
	// OpenCNC (Red Alert 3, IDA round 16, 16.1.3): fails while IMMOBILE / IMMOBILE_ALLOW_ROTATE (ra3MoveBlocked)
	if( ra3MoveBlocked( obj ) )
	{
		return STATE_FAILURE;
	}

	//If we're deployed, don't move! But keep the state around until we can packup (edge case).
	//if( obj->testStatus( OBJECT_STATUS_DEPLOYED ) )
	//{
	//	return STATE_CONTINUE;
	//}

	Path *thePath = ai->getPath();
	if (m_waitingForPath)
	{
		// bump the timer.
		m_pathTimestamp = TheGameLogic->getFrame();
		if (ai->isWaitingForPath()) {
			/// @todo srj -- find a way to sleep for a number of frames here, if possible
			return STATE_CONTINUE;
		}
		if (thePath==nullptr)
		{
			//Kris: 7/01/03 (Temporary debug hook for units not being able to leave maps)
			if( blah )
			{
				blah = blah;
			}
			return STATE_FAILURE;
		}
		m_waitingForPath = false;
		m_pathGoalPosition = m_goalPosition;
		if (this->getAdjustsDestination()) {
				TheAI->pathfinder()->updateGoal(obj, thePath->getLastNode()->getPosition(), thePath->getLastNode()->getLayer());
		} else {
				TheAI->pathfinder()->removeGoal(obj);
		}
		if (!ai->getRetryPath()) {
			m_tryOneMoreRepath = false;
		}
	}

	Bool forceRecompute = false;
	if (thePath==nullptr) {
		forceRecompute = true;
	}
	// OpenCNC (rules 4, M3): Red Alert 3's detour round a unit found no way (76F200's 2, status 201: 803CB0's 37 / 86 go
	// back to 83 StartMove, round 17 fresh check E1): the path made again, once (RA3PushGame.cpp)
	if (RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3TakePathRebuild()) {
		forceRecompute = true;
	}
	// OpenCNC (rules 4, e14_s56: S6; IDA round 28 8084B0, ar28.c 185-355, E1; the coordinator 11-14) Red Alert 3's
	// AIInternalMoveToState asks again only for its t12 (no path; Path33's once; 6D92F0 with PROJECTILE) or when the goal
	// moved after its wait (below): no repath when blocked (a blocked unit is the push's: 76F200's detour, our
	// ra3TakePathRebuild above). GGC_RA3_REPATH_OLD=1: Generals' repath when blocked and stuck or blocked 2 s, as before
	const Bool ra3Repath = RA3Pathfinder::ra3RepathNew();
	Bool blocked=false;
	if (ai->isBlockedAndStuck() || ai->getNumFramesBlocked()>2*LOGICFRAMES_PER_SECOND) {
		PerfStats::count(PerfStats::CNT_REQ_BLOCKED);	// (e14_s56) -perfReport (reads only)
		if (!ra3Repath) {
			forceRecompute = true;
			blocked = true;
			m_blockedRepathTimestamp = TheGameLogic->getFrame();
			// Intense debug logging jba.
			//DEBUG_LOG(("Info - Blocked - recomputing."));
		}
	}

	//Determine if we are on a cliff cell... if so, use the climbing model condition
	//instead of moving.
	Int cellX = REAL_TO_INT( obj->getPosition()->x / PATHFIND_CELL_SIZE );
	Int cellY = REAL_TO_INT( obj->getPosition()->y / PATHFIND_CELL_SIZE );

	PathfindCell* cell = TheAI->pathfinder()->getCell( obj->getLayer(), cellX, cellY );
	ModelConditionFlagType setConditionFlag = MODELCONDITION_MOVING;
	// Totally hacky set of conditions to make col. burton's monkey ass not slide down
	// the cliffs backwards.  This could use some improvement at some point.  jba. 31DEC2002
	if (cell && cell->getType() == PathfindCell::CELL_CLIFF && !cell->getPinched()) {

		if (ai->isCurLocomotorMovingBackwards()) {
			setConditionFlag = MODELCONDITION_RAPPELLING;
			obj->clearModelConditionState( MODELCONDITION_CLIMBING );
		} else {
			setConditionFlag = MODELCONDITION_CLIMBING;
			obj->clearModelConditionState( MODELCONDITION_RAPPELLING );
		}
	}
	if (ai->getNumFramesBlocked()>LOGICFRAMES_PER_SECOND/4)
	{
		obj->clearModelConditionState( MODELCONDITION_MOVING );
	}
	else
	{
		//Clear climbing if modelConditionFlag is not climbing
		if( setConditionFlag == MODELCONDITION_MOVING )
		{
			obj->clearModelConditionState( MODELCONDITION_CLIMBING );
			obj->clearModelConditionState( MODELCONDITION_RAPPELLING );
		}

		obj->setModelConditionState(MODELCONDITION_MOVING);

		if (setConditionFlag!=MODELCONDITION_MOVING) {
			obj->setModelConditionState( setConditionFlag );
		}

	}

	// OpenCNC (rules 4, e14_s56: S6; 8084B0, E1) Path33's once: a path with +33 (6A56E0 with a4 1: 7866A0's straight line
	// with the failed curve) and not yet +34, its locomotor braking within a step (777B80, Locomotor::ra3BrakePerStep, at
	// least the speed, Locomotor+56) and its cursor off the head node: the path asked again once (+34 on), a speed above 0
	// set to 0. Nothing of ours sets +33 yet (RA3MoverPath::m_specialEnd; who should: round 32): no effect now
	if (ra3Repath && thePath != nullptr && RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() != nullptr && RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() != nullptr)
	{
		RA3Mover *mover = RA3AIUpdateInterface::fromAI(ai)->getRA3Mover();
		RA3MoverPath &moverPath = mover->getPath();
		if (moverPath.specialEnd() && !moverPath.specialEndRepathed() && moverPath.cursor() >= 0
			&& moverPath.cursor() != moverPath.head() && RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor()->ra3BrakePerStep(obj) >= mover->getLoco().speed)
		{
			forceRecompute = true;
			if (mover->getLoco().speed > 0.0f)
				mover->getLoco().speed = 0.0f;
			moverPath.setSpecialEndRepathed(true);
		}
	}

	// (e14_s56: S6) 8084B0 has this too: 6D92F0 (AI+528 & 8, AI vt+628 0: the air alone) with KindOf 26 PROJECTILE: the
	// timer 0 and t12. STAND-IN (round 32): canComputeQuickPath for 6D92F0
	if (ai->canComputeQuickPath()) {
		if (obj->isKindOf(KINDOF_PROJECTILE)) {
			m_pathTimestamp = 0; // We can compute paths cheap, so don't delay to recompute.  jba.
			forceRecompute = true;
		}
	}

	if (thePath != nullptr)
		ai->setLocomotorGoalPositionOnPath();

	// OpenCNC (rules 4, e14_s56: S6; 8084B0 ar28.c 306-321, E1) Red Alert 3's wait before the goal's move is looked at: 15
	// frames x the time scale (CDBC58 15.0 x GameLogic+0x1BC; ours has no time scale: LOGICFRAMES_PER_SECOND), not Generals'
	// 10 (both "more than"); while the root machine is in 69 AIMoveForBoarding (6D9AE0) ten times that (CB1B08), and then
	// nothing is asked, t12 neither, unless the unit is further than 200 (CB1B04) from the goal in 3-D. (Our machine does
	// not build 69 yet: its number as a Generals AIStateType, RA3_ONLY_BASE + 69.) The goal moved: 7F8960, |G - O|^2 <=
	// |G - P|^2 / 100 in XY with the goal at the path's delivery (this+52), as isSamePosition. GGC_RA3_REPATH_OLD=1:
	// Generals' 10 frames, as before
	UnsignedInt repathWait = MIN_REPATH_TIME;
	Bool repathFar = TRUE;
	if (ra3Repath)
	{
		repathWait = (UnsignedInt)LOGICFRAMES_PER_SECOND;
		if (RA3StateMachine::usedFor(obj) && ai->getCurrentStateID() == (StateID)(RA3States::RA3_ONLY_BASE + 69))
		{
			repathWait *= 10;
			const Real dx = obj->getPosition()->x - m_goalPosition.x;
			const Real dy = obj->getPosition()->y - m_goalPosition.y;
			const Real dz = obj->getPosition()->z - m_goalPosition.z;
			repathFar = sqrtf(dz * dz + dy * dy + dx * dx) > 200.0f;
		}
	}
	// if our goal has moved, recompute our path
	if ((forceRecompute || TheGameLogic->getFrame() - m_pathTimestamp > repathWait) && repathFar)
	{
		if (forceRecompute || !isSamePosition(obj->getPosition(), &m_pathGoalPosition, &m_goalPosition ))
		{
			PerfStats::count(PerfStats::CNT_REQ_REPATH);	// (e14_s56) -perfReport (reads only)
			// goal moved - repath
			if (!computePath())
			{
				//Kris: 7/01/03 (Temporary debug hook for units not being able to leave maps)
				if( blah )
				{
					blah = blah;
				}
				return STATE_FAILURE;
			}

			// srj sez: must re-set setLocoGoal after computePath, since computePath
			// can set the loco goal to NONE...
			if (ai->getPath() != nullptr)
				ai->setLocomotorGoalPositionOnPath();
			else
			{
				return STATE_CONTINUE;
			}
		}
	}

	//
	// Check if we have reached our destination
	//
	Real onPathDistToGoal = ai->getLocomotorDistanceToGoal();
	//DEBUG_LOG(("onPathDistToGoal = %f %s",onPathDistToGoal, obj->getTemplate()->getName().str()));
	// OpenCNC (IDA round 14, 14.4.4: 7F6940): a Red Alert 3 unit is also there when it still wants to go faster than it
	// does and has less than two frames' way left (it slides the rest: there is no stop on the spot). (2026-11-02) Not
	// on the way to attack (isAttack: approach, pursuit): our next state does not let it slide, it stopped short of the
	// point it was to attack from, at the edge of its range, asked for its attack path again within 3 frames and waited
	// 2 s, over and over (a Terror Drone 60 from the tank it was to jump on: scenario attach). GGC_RA3_ARRIVE_ATTACK_OLD=1:
	// as before
	const Bool arriveOld = GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD") && GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD")[0] == '1';
	const Bool arriveAttackOld = GGC_LOGIC_ENV("GGC_RA3_ARRIVE_ATTACK_OLD") && GGC_LOGIC_ENV("GGC_RA3_ARRIVE_ATTACK_OLD")[0] == '1';
	Bool ra3There = FALSE;
	if (!arriveOld && ai->hasCurLocomotor() && obj->getPhysics() && RA3StateMachine::usedFor(obj)
		&& (arriveAttackOld || !isAttack()))
	{
		const Real v = obj->getPhysics()->getForwardSpeed2D();
		// (rules 4, P0-4 rules-4 health check, test9, 2026-11-06) with Red Alert 3's mover (RA3Mover::handles) 7F6940 as
		// IDA round 18 reads it (E1, fsm_child.c 7F6940; the same as 86's RA3MoveToGoalOnPathState::arrival): AI+392 is
		// the way on past the path's end (AI392), not the desired speed (round 14's reading, kept for the old mover):
		// there early only when the path goes on further than the speed and less than two frames are left. With round
		// 14's reading the new mover, which does not brake before the end, was "there" with two steps to go and stopped
		// dead 10 short (test9.1's Guardian home 10.7 from its guard point). GGC_RA3_ARRIVE18_OLD=1: round 14's reading
		const Bool arrive18Old = GGC_LOGIC_ENV("GGC_RA3_ARRIVE18_OLD") && GGC_LOGIC_ENV("GGC_RA3_ARRIVE18_OLD")[0] == '1';
		const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
		// Command & Conquer 3's (1.9: 582FC3, and 58EDAD, the way on 0 as a move begins) is the same, whatever moves it.
		// GGC_CC3_ARRIVE_OLD=1: round 14's reading for what RA3Mover does not move, as before
		const Bool cc3ArriveOld = GGC_LOGIC_ENV("GGC_CC3_ARRIVE_OLD") && GGC_LOGIC_ENV("GGC_CC3_ARRIVE_OLD")[0] == '1';
		const Bool cc3 = Sage::currentGame() == Sage::Game::TiberiumWars && Sage::cc3Sage2() && !cc3ArriveOld;
		if (!arrive18Old && ra3Ai != nullptr && (cc3 || RA3Mover::handles(obj, ra3Ai->getRA3CurLocomotor())))
			ra3There = ai->getPathExtraDistance() > v && onPathDistToGoal < 2.0f * v;
		else
			ra3There = v > 0.0f && ai->getDesiredSpeed() > v && onPathDistToGoal < 2.0f * v;
	}
	// OpenCNC (P0-5 path cap, rules 4): not there on a partial path (its extend is asked for). (e19_exp; IDA round 31 B 31.1.9,
	// E1: 8084B0 ends each frame with 7F8FF0, which looks not at completeness: a unit on a partial path stops at its end, and
	// asks no more extends; the coordinator 11-14) there on a partial path too, its extend dropped (ra3DropExtend); an odd
	// unit's partial path never turns complete (6B26E0's exact match), so it extended at a standstill every frame (a
	// nanocore 8447 times). It goes with the four route switches (round 31 B 31.1.9: one package with G20_COMPLETE; under them
	// 41% of the extends came from units standing at their partial path's end): turned with them (r31 T6-4, the four-switch
	// package B, the coordinator 11-16): there by default in a rules-4 game (RA3Pathfinder::ra3FourDefaultOld);
	// GGC_RA3_PARTIAL_ARRIVE_OLD=1: not there, as before; =0: there anywhere
	const Bool partialArriveOld = RA3Pathfinder::ra3FourDefaultOld( GGC_LOGIC_ENV("GGC_RA3_PARTIAL_ARRIVE_OLD") );
	if (ai->hasCurLocomotor() && (onPathDistToGoal < ai->getCurLocomotorCloseEnoughDist() || ra3There)
		&& (!(RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3PathPartial()) || !partialArriveOld))
	{
		if (ai->isDoingGroundMovement()) {
			// sanity check
			Coord3D delta;
			Coord3D goalPos = m_goalPosition;
			if (ai->getPath()->getLastNode()) {
				goalPos = *ai->getPath()->getLastNode()->getPosition();
			}
			delta.x = obj->getPosition()->x - goalPos.x;
			delta.y = obj->getPosition()->y - goalPos.y;
			delta.z = 0;
			if (delta.length() > 4*PATHFIND_CELL_SIZE_F) {
				//DEBUG_LOG(("AIInternalMoveToState Trying to finish early.  Continuing..."));
				onPathDistToGoal = ai->getLocomotorDistanceToGoal();
				return STATE_CONTINUE;
			}
		}
		// we have reached the end of the path
		if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai))
			if (ra3Ai->ra3PathPartial())
				ra3Ai->ra3DropExtend();	// (e19_exp) a partial path's end
		if (getAdjustsDestination())
		{
			ai->setLocomotorGoalNone();
		}
		DEBUG_ASSERTLOG(!getMachine()->getWantsDebugOutput(), ("AIInternalMoveToState::update: reached end of path, exiting state with success"));
		//Kris: 7/01/03 (Temporary debug hook for units not being able to leave maps)
		if( blah )
		{
			blah = blah;
		}
		return STATE_SUCCESS;
	}

	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
void AIMoveToState::onExitSage( StateExitType status )
{
	AIInternalMoveToState::onExit( status );
	// OpenCNC (rules 4, R40D-6) Generals' move to a point stands for the original's state 1 UnitAIMoveToGoalState (cleanup
	// 7F6D30, E1: no path kept without status 157), not for AIInternalMoveToState's 808370 (AIAttackMoveToState too)
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(getMachineOwner()))
		ra3Ai->ra3MoveEndAs7F6D30();
	// OpenCNC (rules 4, M3 item 2): Red Alert 3's move on a path ends: its speed cap goes (802FD0, the onExit of
	// UnitAIMoveOnPathState 86: round 17's state_defs.tsv, E2)
	RA3Push::onMoveStateExit( getMachineOwner() );
}

//----------------------------------------------------------------------------------------------------------
void AIMoveOutOfTheWayState::onExitSage( StateExitType status )
{
	AIInternalMoveToState::onExit(status);
	RA3Push::onMoveStateExit( getMachineOwner() );	// (OpenCNC, rules 4 M3: 803120's 86 as AIMoveToState)
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	if (ai) {
		ai->destroyPath();
		ai->setCanPathThroughUnits(false);
		ai->clearMoveOutOfWay();
	}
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
StateReturnType AIFollowPathState::onEnterSage()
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
	StateReturnType ret = AIInternalMoveToState::onEnter();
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
void AIFollowPathState::onExitSage( StateExitType status )
{
	// (rules 4, F-21c corrected) the empty 6 (onEnter) began no move: none ended here
	const AIUpdateInterface *ra3Ai = getMachineOwner()->getAI();
	if (!(m_index == 0 && ra3Ai && ra3Ai->friend_getGoalPathPosition( 0 ) == nullptr && RA3AIUpdateInterface::ra3OneSlotOn() &&
	      static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_PATH))
		AIInternalMoveToState::onExit( status );
	// OpenCNC (rules 4, M3 item 2): the speed cap goes (80BA70, the onExit of AIFollowPathState: state_defs.tsv, E2)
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
StateReturnType AIFollowPathState::updateSage()
{
	// (rules 4, F-21c corrected) entered with an empty path (onEnter): nothing to do till the next command (its goal path is
	// only changed by a new command, which leaves this state first)
	if (m_index == 0 && getMachineOwner()->getAI() && getMachineOwner()->getAI()->friend_getGoalPathPosition( 0 ) == nullptr &&
	    RA3AIUpdateInterface::ra3OneSlotOn() && static_cast<AIStateMachine*>(getMachine())->aiStateTypeOf(getID()) == AI_FOLLOW_PATH)
		return STATE_CONTINUE;
	getMachine()->setGoalPosition(&m_goalPosition);
	// do movement
	StateReturnType status = AIInternalMoveToState::update();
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
StateReturnType AIMoveAndEvacuateState::updateSage()
{
	Object *obj = getMachine()->getOwner();
	if (obj->isEffectivelyDead())
	{
		return ra3AttackFail(getMachineOwner(), __LINE__);
	}

	// do movement
	StateReturnType status = AIInternalMoveToState::update();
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
StateReturnType AIAttackMoveToState::onEnterSage()
{
	Object *owner = getMachineOwner();
	AIUpdateInterface *ai = owner->getAI();
	m_attackMoveMachine->clear();
	m_attackMoveMachine->setState( AI_IDLE );
	m_commandSrc = ai->getLastCommandSource();
	m_retryCount = ATTACK_RETRY_COUNT;
	m_frameToSleepUntil = 0;
	// OpenCNC (rules 4, result-A package 1; R41A-4, E2: 81A990, the original's AIAttackMoveToState enter, sets the model
	// condition 153 ATTACK_MOVING; 80C1E0, its exit, clears it) ATTACK_MOVING on (the miners' neutral attack-moves; all of them
	// with GGC_RA3_ATTACKMOVE_OLD=1 / GGC_RA3_JET33_OLD=1). GGC_RA3_ATTACKMOVE_MC153_OLD=1: not
	if ( RA3AIUpdateInterface::ra3AttackMoveMc153On() )
		owner->setModelConditionState( MODELCONDITION_ATTACK_MOVING );

	return AIMoveToState::onEnter();
}

//----------------------------------------------------------------------------------------------------------
void AIAttackMoveToState::onExitSage( StateExitType status )
{
	m_attackMoveMachine->setState(AI_IDLE);
	AIMoveToState::onExit(status);
	if ( RA3AIUpdateInterface::ra3AttackMoveMc153On() )	// (rules 4, result-A package 1: 80C1E0)
		getMachineOwner()->clearModelConditionState( MODELCONDITION_ATTACK_MOVING );
}

//----------------------------------------------------------------------------------------------------------
StateReturnType AIAttackMoveToState::updateSage()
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
		AIMoveToState::onEnter();
		forceRepath();
	}

	StateReturnType ret = AIMoveToState::update();
	if (ret != STATE_CONTINUE) {
		if (m_retryCount<1) return ret;
		/* check for close enough. */
		Real distSqr = sqr(owner->getPosition()->x - m_pathGoalPosition.x) + sqr(owner->getPosition()->y-m_pathGoalPosition.y);
		if (distSqr < sqr(ATTACK_CLOSE_ENOUGH_CELLS*PATHFIND_CELL_SIZE_F)) {
			return ret;
		}
		DEBUG_LOG(("AIAttackMoveToState::update Distance from goal %f, retrying.", sqrt(distSqr)));

		ret = STATE_CONTINUE;
		m_retryCount--;
		// Sleep 3 seconds.  We can attack during these frames, just not move.
		m_frameToSleepUntil = TheGameLogic->getFrame() + 3*LOGICFRAMES_PER_SECOND;
	}
	return ret;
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

StateReturnType AIAttackFireWeaponState::onEnterSage()
{
	// contained by AIAttackState, so no separate timer
	DEBUG_ASSERTCRASH(m_att != nullptr, ("m_att may not be null"));

	Object *obj = getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();

	// Passive stuff will approach but not attack, so we check here (after approach is complete)
	UnsignedInt adjust = ai->getMoodMatrixActionAdjustment(MM_Action_Attack);
	if ((adjust & MAA_Action_Ok) == 0)
	{
		return ra3AttackFail(getMachineOwner(), __LINE__);
	}
	Object *victim = getMachineGoalObject();

	if (victim && obj->getTeam()->getPrototype()->getTemplateInfo()->m_attackCommonTarget) {
		if (obj->getTeam()->getTeamTargetObject()==nullptr) {
			obj->getTeam()->setTeamTargetObject(victim);
		}
	}

	if ( !ra3AiFire14On() )	// (rules 4, E251 12-14, AI_FIRE14: R51-08, the weapon's)
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_FIRING_WEAPON ) );
	// (rules 4, round 24 D 24.7 (a)) the request this frame, its PreFire the next (update: ra3PreFireRequestMatured)
	Weapon *requested = obj->getCurrentWeapon();
	const Coord3D *rauGoalPos = (victim == nullptr && m_att != nullptr && !m_att->isAttackingObject() &&
		requested != nullptr && RA3Weapon::orNone(requested).rauPointPreFireOn()) ? getMachineGoalPosition() : nullptr;
	if ( requested != nullptr && !RA3WeaponTemplate::of(requested->getTemplate()).ra3FiringStatusAllows( obj ) )
	{
		// (E275, FIRE_STATUS: 6FEB30) firing status blocks prefire too
	}
	else if ( rauGoalPos != nullptr )
	{
		if ( RA3Weapon::orNone(requested).ra3PreFireRequestMaturedAt( obj, rauGoalPos ) )
			RA3Weapon::orNone(requested).preFireWeaponAt( obj, rauGoalPos );
	}
	else if ( requested == nullptr || victim == nullptr || RA3Weapon::orNone(requested).ra3PreFireRequestMatured( obj, victim ) )
		obj->preFireCurrentWeapon( getMachineGoalObject() );
	// OpenCNC (S3-2): Red Alert 3: let fire the frame before too (a weapon ready again in the middle of an attack): it
	// fires now, not next frame
	if (m_att && ra3WeaponPermit(obj) && m_att->firesOnEntry())
		return update();
	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
/**
 * Fire the owner's weapon once and exit.
 */

StateReturnType AIAttackFireWeaponState::updateSage()
{
	// contained by AIAttackState, so no separate timer

	Object *obj = getMachineOwner();
	Object* victim = getMachineGoalObject();

	if (m_att->isAttackingObject())
	{
		// (OpenCNC, IDA round 14, 14.2.1) a FinishAttackOnceStarted weapon aiming at a dying target is waited for (it
		// does not fire at it then)
		if (victim && victim->isEffectivelyDead() && obj->getCurrentWeapon() && RA3Weapon::orNone(obj->getCurrentWeapon()).ra3Finishing() &&
				obj->getCurrentWeapon()->getStatus() == PRE_ATTACK)
			return STATE_CONTINUE;
		// if our target is dead, go ahead and stop.
		if (!victim || victim->isEffectivelyDead())
			return ra3AttackFail(getMachineOwner(), __LINE__);
	}
	WeaponSlotType wslot;
	Weapon* weapon = obj->getCurrentWeapon(&wslot);
	if (!weapon)
	{
		return ra3AttackFail(getMachineOwner(), __LINE__);
	}

	WeaponStatus status = weapon->getStatus();
	if (status == PRE_ATTACK)
	{
		// OpenCNC (rules 4, E221 12-12, 10'-a PREFIRE_ABORT / LOS-10-1 (b)) the request while it PreFires (ra3PreFireRequest; =1: none)
		ra3PreFireRequest( obj, weapon, victim, m_att != nullptr && !m_att->isAttackingObject() ? getMachineGoalPosition() : nullptr );
		return STATE_CONTINUE;
	}
	else if (status != READY_TO_FIRE)
	{
		return ra3AttackFail(getMachineOwner(), __LINE__);
	}

	/**
		this is the weird case where we have multi turrets, and turret 'a' wants
		to fire, but someone has changed the current weapon to be one not on him.
		rather than addressing the situation, we just punt and wait for it to clear
		up on its own.
	*/
	if (m_att && !m_att->isWeaponSlotOkToFire(wslot))
	{
		return ra3AttackFail(getMachineOwner(), __LINE__);
	}

	// OpenCNC (rules 4, E145 12-04, the weapon package two: WPN-1) moving without CanFireWhileMoving / MeleeWeapon: no request,
	// no shot this frame (Weapon::ra3MoveGateBlocks); the state waits
	// OpenCNC (rules 4, E221 12-12, 10'-a PREFIRE_ABORT: R50TA-2 t50a f-4, E3) a PreFire due now with the latch of the frame before goes off
	// though the unit moves now (Weapon::ra3PreFireDueNow; =1: never)
	if (RA3Weapon::orNone(weapon).ra3MoveGateBlocks(obj) && !RA3Weapon::orNone(weapon).ra3PreFireDueNow(obj))
		return STATE_CONTINUE;
	if (!RA3WeaponTemplate::of(weapon->getTemplate()).ra3FiringStatusAllows(obj))
		return STATE_CONTINUE;
	// OpenCNC (Red Alert 3): a weapon that has not aimed at this target yet aims first (its PreAttackDelay), also one
	// that became the current weapon after the attack began (Tanya's charge, once she has attached herself)
	// (S3-2) with Red Alert 3's times, when the original's weapon states aim (PreFire): Weapon::ra3WantsPreFire
	if (TheGlobalData->m_ra3Only && victim && RA3Weapon::orNone(weapon).ra3WantsPreFire(victim, obj))
	{
		// (rules 4, round 24 D 24.7 (a)) the request a frame before its PreFire
		if (!RA3Weapon::orNone(weapon).ra3PreFireRequestMatured(obj, victim))
			return STATE_CONTINUE;
		weapon->preFireWeapon(obj, victim);
		if (weapon->getStatus() == PRE_ATTACK)
			return STATE_CONTINUE;
	}
	else if (TheGlobalData->m_ra3Only && victim == nullptr && m_att != nullptr && !m_att->isAttackingObject() && RA3Weapon::orNone(weapon).rauPointPreFireOn())
	{
		const Coord3D *goalPos = getMachineGoalPosition();
		if (RA3Weapon::orNone(weapon).ra3WantsPreFireAt(goalPos, obj))
		{
			if (!RA3Weapon::orNone(weapon).ra3PreFireRequestMaturedAt(obj, goalPos))
				return STATE_CONTINUE;
			RA3Weapon::orNone(weapon).preFireWeaponAt(obj, goalPos);
			if (weapon->getStatus() == PRE_ATTACK)
				return STATE_CONTINUE;
		}
	}

	// OpenCNC (S3-2): Red Alert 3: this frame's check passed too (the original works it out on the shot's frame as well)
	if (m_att && ra3WeaponPermit(obj))
		m_att->notePermitted();

	// must adjust the state BEFORE calling fireWeapon, for FX to work correctly...
	if (!RA3Weapon::ra3FireMcAfter(obj))	// (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: after the shot, below)
		obj->setFiringConditionForCurrentWeapon();

	if (m_att->isAttackingObject())
	{
    // Since it is very late in the project, and there is no call for such code...
    // there is currently no support here for linked turrets, as regards Attacking Objects (victims)
    // If the concept of linked turrets is further developed then God help you, and put more code right here
    // that lookl like the //LINKED TURRETS// block, below


		RA3AIUpdateInterface::ra3FireRoundNeutralNote(obj, "AIAttackFireWeaponState, an object");	// (rules 4, E192 12-07, FIRE_ROUND 4-6: a census)
		obj->fireCurrentWeapon(victim);

		//Kris: October 21, 2003 - Patch 1.01
		//Fixes cases where some units couldn't transfer their attack to a different object. One example was Colonel Burton attacking
		//any GLA structure. When the structure was destroyed becoming a hole, Burton would stop attacking. Even though there is code
		//to transfer attackers (AIUpdateInterface::transferAttack), it is unable to modify our current victim in our attack state
		//machine. When we move immediately to the aim state in the same frame as the transfer (after this call in fact), the victim
		//was still pointing to the building and not the hole we transferred to. This code fixes that.
		if( victim != obj->getAI()->getCurrentVictim() )
		{
			getMachine()->setGoalObject( obj->getAI()->getCurrentVictim() );
		}

		// clear this, just in case.
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IGNORING_STEALTH ) );
		Real continueRange = weapon->getContinueAttackRange();
		if (
			continueRange > 0.0f &&
			victim &&
			(victim->isDestroyed() || victim->isEffectivelyDead() || (victim->isKindOf(KINDOF_MINE) && victim->testStatus(OBJECT_STATUS_MASKED)))
		)
		{
			const Coord3D* originalVictimPos = m_att ? m_att->getOriginalVictimPos() : nullptr;
			if (originalVictimPos)
			{
				// note that it is important to use getLastCommandSource here; this allows
				// dozers that were ordered to clear mines by the human to continue to autoacquire,
				// but not if they were ordered by ai.
				AIUpdateInterface* ai = obj->getAI();
				CommandSourceType lastCmdSource = ai ? ai->getLastCommandSource() : CMD_FROM_AI;
				PartitionFilterSamePlayer filterPlayer( victim->getControllingPlayer() );
				PartitionFilterSameMapStatus filterMapStatus(obj);
				PartitionFilterPossibleToAttack filterAttack(ATTACK_NEW_TARGET, obj, lastCmdSource);
				PartitionFilter *filters[] = { &filterAttack, &filterPlayer, &filterMapStatus, nullptr };
				// note that we look around originalVictimPos, *not* the current victim's pos.
				victim = ThePartitionManager->getClosestObject( originalVictimPos, continueRange, FROM_CENTER_2D, filters );// could be null. this is ok.
				if (victim)
				{
					getMachine()->setGoalObject(victim);
					m_att->notifyNewVictimChosen(victim);
				}
			}
		}
	}
	else
	{

		RA3AIUpdateInterface::ra3FireRoundNeutralNote(obj, "AIAttackFireWeaponState, a point");	// (rules 4, E192 12-07, FIRE_ROUND 4-6: a census)
    if( getMachineOwner()->getAI()->areTurretsLinked() ) //LINKED TURRETS
    {
      // it doesn;t matter which weapon slot is locked, current or whatever
      for ( Int slot = PRIMARY_WEAPON; slot < RA3_WEAPONSLOT_COUNT ; slot++ )
      {
        // were firing with all barrels
        Weapon *weapon = obj->getWeaponInWeaponSlot( (WeaponSlotType)slot );
        if ( weapon )
        {
          if ( weapon->fireWeapon(obj, getMachineGoalPosition()) ) //fire() returns 'reloaded'
            obj->releaseWeaponLock(LOCKED_TEMPORARILY);// unlock, 'cause we're loaded

	  	    obj->notifyFiringTrackerShotFired(weapon, INVALID_ID);
        }
      }
    }
    else
		obj->fireCurrentWeapon(getMachineGoalPosition());
		// clear this, just in case.
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IGNORING_STEALTH ) );
	}

	// OpenCNC (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: R48A-21 79BDE0, E1) the firing model condition after the shot
	if (RA3Weapon::ra3FireMcAfter(obj))
		obj->setFiringConditionForCurrentWeapon();
	m_att->notifyFired();

	return ra3AttackDone(getMachineOwner(), __LINE__);
}

//----------------------------------------------------------------------------------------------------------
/**
	Stop firing.
	*/
void AIAttackFireWeaponState::onExitSage( StateExitType status )
{
	// contained by AIAttackState, so no separate timer
	Object *obj = getMachineOwner();
	// (rules 4, E251 12-14, AI_FIRE14: R51-08) 14 the weapon's: left as it is
	obj->clearStatus( ra3AiFire14On() ? MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IGNORING_STEALTH )
		: MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_IS_FIRING_WEAPON, OBJECT_STATUS_IGNORING_STEALTH ) );

	// this can occur if we start a preattack (eg, bayonet)
	// and the target moves out range before we can actually "fire"...
	// leaving us thinking we're still "pre attacking". cancel this state
	// to avoid confusion. (srj)
	Weapon* weapon = obj->getCurrentWeapon();
	if (weapon && weapon->getStatus() == PRE_ATTACK)
	{
		weapon->setPreAttackFinishedFrame(0);
		RA3Weapon::orNone(weapon).clearRA3Aim();// (OpenCNC, Red Alert 3) to aim again before it fires
		RA3Weapon::orNone(weapon).ra3PreFireCut(obj);	// (rules 4, E202 12-07, 8b-3 PREFIRE_STATUS: 7424D0, the PreFire's 14 off; =1: nothing)
	}
	else if (weapon && RA3Weapon::orNone(weapon).isRA3PreFired())
		RA3Weapon::orNone(weapon).clearRA3Aim();// (S3-2) aimed, then left before the shot: it aims again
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
StateReturnType AIEnterState::updateSage()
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

	StateReturnType code = AIInternalMoveToState::update();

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
