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

// SageAIStatesShared.inl -- the later SAGE games' idle, move and fire states, one text for two classes each: SageAIIdleState,
// SageAIInternalMoveToState, SageAIAttackFireWeaponState, and Generals' AIIdleState, AIInternalMoveToState and
// AIAttackFireWeaponState, which the states not cut from Generals' yet still are or contain in these games (SageAIStates.h's
// list). SageAIStates.cpp includes it once for each, with SAGE_IDLE_STATE, SAGE_MOVE_STATE and SAGE_FIRE_STATE defined. When
// the last of those states has its own class: Generals' include and its SAGE branches in AIStates.cpp go, and this file goes
// into SageAIStates.cpp. Red Alert 3 1.12: idle 7F0400 / 830470; move 817C90 / 8084B0 / 808370; fire 7FBC90 / 7FBE90 / 7F0D00.

//----------------------------------------------------------------------------------------------------------
StateReturnType SAGE_IDLE_STATE::onEnterSage()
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

//----------------------------------------------------------------------------------------------------------
void SAGE_IDLE_STATE::doInitIdleStateSage()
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

//----------------------------------------------------------------------------------------------------------
/**
 * Just sit there.
 */
StateReturnType SAGE_IDLE_STATE::updateSage()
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
					// back: the engine's guard-retaliate, around where it stood (RA3AIUpdateInterface::setRA3Stance)
					// (R5.8: not from inside a transport or building: it fires from there)
					const RA3AIUpdateInterface *stanced = RA3AIUpdateInterface::fromAI(ai);	// (another game's AI: as on GUARD)
					if (TheGlobalData->m_ra3Only && (stanced == nullptr || stanced->getUnitStance() == RA3AIUpdateInterface::UNIT_STANCE_GUARD) &&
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
/**
 * We are initiating a moveTo action.
 * Pathfind from m_goalPosition to goal.
 */
StateReturnType SAGE_MOVE_STATE::onEnterSage()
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

//----------------------------------------------------------------------------------------------------------
/**
 * Start playing the object's move sound.
 */
void SAGE_MOVE_STATE::startMoveSoundSage()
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

//----------------------------------------------------------------------------------------------------------
/**
 * We are leaving the moveTo state.
 */
void SAGE_MOVE_STATE::onExitSage( StateExitType status )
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

//----------------------------------------------------------------------------------------------------------
/**
 * Execute the moveTo behavior towards GoalPosition.
 */
StateReturnType SAGE_MOVE_STATE::updateSage()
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
		const Bool cc3 = Sage::tiberiumGame() && !cc3ArriveOld;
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
StateReturnType SAGE_FIRE_STATE::onEnterSage()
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
StateReturnType SAGE_FIRE_STATE::updateSage()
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
void SAGE_FIRE_STATE::onExitSage( StateExitType status )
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
