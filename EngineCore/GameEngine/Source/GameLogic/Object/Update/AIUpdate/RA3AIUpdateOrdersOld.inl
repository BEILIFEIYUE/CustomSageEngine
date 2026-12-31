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

// RA3AIUpdateOrdersOld.inl -- the orders' old ways, which only a switch at 1 reaches (included by RA3AIUpdateOrders.cpp)

/// CSE_RA3_YIELD_OLD=1: a path out of its way for ten seconds
void RA3AIUpdateInterface::ra3OldMoveAway( Object *unit )
{
	const ObjectID id = unit->getID();
	if (m_stateMachine->aiStateTypeOf( m_stateMachine->getTemporaryState() ) == AI_MOVE_OUT_OF_THE_WAY && (m_moveOutOfWay1 == id || m_moveOutOfWay2 == id))
	{
		if (m_isBlocked)
			setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND*2);
		return;
	}
	m_moveOutOfWay2 = m_moveOutOfWay1;
	m_moveOutOfWay1 = id;
	Object *before = TheGameLogic->findObjectByID(m_moveOutOfWay2);
	Path *pathBefore = before != nullptr && before->getAI() != nullptr ? before->getAI()->getPath() : nullptr;
	Path *unitPath = unit->getAI() != nullptr ? unit->getAI()->getPath() : nullptr;
	if (unitPath == nullptr)
		return;
	Path *newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, before, pathBefore);
	if (newPath == nullptr && !canPathThroughUnits())
	{
		setCanPathThroughUnits(TRUE);
		newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, before, pathBefore);
	}
	if (newPath == nullptr)
		return;
	destroyPath();
	m_path = newPath;
	wakeUpNow();
	m_stateMachine->setTemporaryState(AI_MOVE_OUT_OF_THE_WAY, 10*LOGICFRAMES_PER_SECOND);
	if (m_path != nullptr && !getObject()->isKindOf(KINDOF_NO_COLLIDE))
		TheAI->pathfinder()->moveAllies(getObject(), m_path);
}

/// CSE_RA3_ATTACKSET_AIM_OLD=1: the ATTACKING set while it attacks, and for the locomotor's ResubmergeDelay after its last shot
UpdateSleepTime RA3AIUpdateInterface::ra3OldAttackingSet()
{
	const Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (isAttacking())
	{
		if (m_curLocomotorSet != LOCOMOTORSET_ATTACKING)
			chooseLocomotorSet(LOCOMOTORSET_ATTACKING);
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_curLocomotorSet != LOCOMOTORSET_ATTACKING)
		return UPDATE_SLEEP_FOREVER;
	UnsignedInt lastShot = 0;
	for (Int i = 0; i < obj->getWeaponSlotCount(); ++i)
		if (const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)i))
			lastShot = max(lastShot, w->getLastShotFrame());
	const UnsignedInt until = lastShot + getCurLocomotorResubmergeDelay();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= until)
	{
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(until - now);
}

/// CSE_RA3_TURRET_TIMER_OLD=1, CSE_RA3_MOOD_RESET_OLD=1, and Command & Conquer 3's: the first look ForceIdleFramesCount after it idles
void RA3AIUpdateInterface::ra3OldRestartLook()
{
	m_nextMoodCheckTime = TheGameLogic->getFrame() + TheAI->getAiData()->m_forceIdleFramesCount;
	m_randomlyOffsetMoodCheck = TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E254 12-14, TURRET_ARC_PICK: R51E-84, 80E250, E2) the look's candidates inside an arc of the object's turrets (a turret
/// without a MaxDeflection takes all; AIUpdateInterface::ra3AnyTurretInArc), from the body's facing to the candidate's position
class PartitionFilterRA3ArcAny : public PartitionFilter
{
public:
	PartitionFilterRA3ArcAny( const Object *owner ) : m_owner( owner ) { }
	virtual Bool allow( Object *other ) override
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(m_owner);
		return ai == nullptr || ai->ra3AnyTurretInArc( ThePartitionManager->getRelativeAngle2D( m_owner, other->getPosition() ) );
	}
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3ArcAny"; }
#endif
private:
	const Object *m_owner;
};

class PartitionFilterRA3ChooserGate : public PartitionFilter
{
public:
	PartitionFilterRA3ChooserGate( const Object *owner, Real baseVision, Bool checkVisionRules, Bool frontOnly, PartitionFilter *inner )
		: m_owner( owner ), m_baseVision( baseVision ), m_checkVisionRules( checkVisionRules ), m_frontOnly( frontOnly ), m_inner( inner ) { }
	virtual Bool allow( Object *other ) override
	{
		if ( m_inner != nullptr && !m_inner->allow( other ) )
			return FALSE;
		if ( m_frontOnly )
		{
			const Coord3D *dir = m_owner->getUnitDirectionVector2D();
			const Real dx = other->getPosition()->x - m_owner->getPosition()->x;
			const Real dy = other->getPosition()->y - m_owner->getPosition()->y;
			if ( dx * dir->x + dy * dir->y < 0.0f )
				return FALSE;
		}
		if ( m_checkVisionRules )
		{
			const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(m_owner);
			const Real mult = ai != nullptr ? ai->ra3VisionMultiplierFor( other ) : 1.0f;
			const Real maxDist = m_baseVision * mult;
			const Real distSq = ThePartitionManager->getDistanceSquared( m_owner, other, FROM_BOUNDINGSPHERE_2D );
			if ( distSq > maxDist * maxDist )
				return FALSE;
		}
		return TRUE;
	}
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3ChooserGate"; }
#endif
private:
	const Object *m_owner;
	Real m_baseVision;
	Bool m_checkVisionRules;
	Bool m_frontOnly;
	PartitionFilter *m_inner;
};

/// CSE_RA3_CHOOSER_OLD=1, and Command & Conquer 3's games: the look of the unit, its turrets and its states in one
Object* RA3AIUpdateInterface::ra3OldNextMoodTarget( Bool calledByAI, Bool calledDuringIdle, Real ra3ScanRadius, PartitionFilter *ra3Filter )
{
	Object *obj = getObject();
	RA3AIUpdateInterface *const ra3 = this;
	const RA3AIUpdateModuleData *const ra3Data = ra3 != nullptr ? ra3->getRA3AIUpdateModuleData() : nullptr;

	// if we're dead, we can't attack
	if (obj->isEffectivelyDead())
		return nullptr;

	if (obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY) && !(ra3 != nullptr && ra3->m_ra3ActiveTurretAllowInAbility)) {
		return nullptr;  // we are doing a special ability.  Shouldn't auto-acquire a target at this time.  jba.
	}

	// CustomSageEngine (IDA round 14, 14.2.1): Red Alert 3's timed NO_AUTO_ACQUIRE (ra3NoAutoAcquireFor)
	if (ra3 != nullptr && TheGameLogic->getFrame() < ra3->m_ra3NoAutoAcquireUntil)
		return nullptr;

	const RA3AIUpdateModuleData* d = getRA3AIUpdateModuleData();

	if (calledDuringIdle)
	{
		if ((d->m_autoAcquireEnemiesWhenIdle & AAS_Idle) == 0)
		{
			return nullptr;
		}
	}

// srj sez: this should ignore calledDuringIdle, despite what the name of the bit implies.
	if (isAttacking() && BitIsSet(d->m_autoAcquireEnemiesWhenIdle, AAS_Idle_Not_While_Attacking))
	{
		return nullptr;
	}

	//Check if unit is stealthed... is so we won't acquire targets unless he has
	//AutoAcquireWhenIdle = Yes Stealthed.
	if ( calledDuringIdle )
	{
		if( obj->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
		{
			if( !canAutoAcquireWhileStealthed() )
			{
  			const Object *container = obj->getContainedBy();
  			if( ! (container && container->getContain()->isPassengerAllowedToFire()) )
  			{
					// Sorry, stealthed and not allowed to idle fire when stealthed.
					// Being in a firing container is an exception to this veto.
  				return nullptr;
  			}
			}
		}
	}

	UnsignedInt now = TheGameLogic->getFrame();

	// Check if team auto targets same victim.
	Object *teamVictim = nullptr;
	if (calledByAI && obj->getTeam()->getPrototype()->getTemplateInfo()->m_attackCommonTarget)
	{
		teamVictim = obj->getTeam()->getTeamTargetObject();
		if (teamVictim) {
			// Make sure we can attack the team victim.  Mixed teams can acquire aircraft, and units
			// like toxin tractors shouldn't acquire aircraft. jba. [8/27/2003]
			CanAttackResult result = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, teamVictim, CMD_FROM_AI );
			if( result != ATTACKRESULT_POSSIBLE && result != ATTACKRESULT_POSSIBLE_AFTER_MOVING ) {
				teamVictim = nullptr; // Can't attack him. jba [8/27/2003]
			}
		}

		if (teamVictim && getAttitude()>=ATTITUDE_NORMAL)
			return teamVictim;
	}

	// (7B71A0, E1) one whose AI has no TargetChooserData has no target record (AI+1156): it never looks for itself
	// CSE_RA3_NO_CHOOSER_OLD=1: it looks at Zero Hour's rate, as before
	if (calledByAI && !ra3ChooserData() && asRA3(CSE_LOGIC_ENV("CSE_RA3_NO_CHOOSER_OLD")))
		return nullptr;
	// CustomSageEngine (rules 4, S-C3) the target chooser's own look (calledByAI): with the timer on, 7FE520 first (ra3ScanFrozen:
	// no look, the timer stands still, R35-12), 7FE4C0 (ra3MayPickDynamic: no look), then 8264F0's timer
	// (ra3ScanTimerOn: its frames, no random offset); a look made notes the scan
	const Bool ra3Timer = calledByAI && ra3 != nullptr && ra3->ra3ScanTimerOn();
	if (ra3Timer && ra3->ra3ScanFrozen())
		return nullptr;
	if (calledByAI && ra3 != nullptr && !ra3->ra3MayPickDynamic())
		return nullptr;
	if (ra3Timer)
	{
		ra3->ra3SetUpScan();
		if (now < m_nextMoodCheckTime)
			return nullptr;
		ra3->ra3NoteScan();
	}

	DEBUG_ASSERTCRASH(m_nextMoodCheckTime != 0 || ra3Timer, ("m_nextMoodCheckTime should never be zero here."));

	if (calledByAI && !ra3Timer)	// (S-C3: the timer above when on)
	{
		// make sure it's time to check again.
		if (now < m_nextMoodCheckTime)
			return nullptr;

		Int checkRate = d->m_moodAttackCheckRate;
		m_nextMoodCheckTime = now + checkRate;
		if (m_randomlyOffsetMoodCheck)
		{
			Int halfRate = checkRate >> 1;
			m_nextMoodCheckTime = (UnsignedInt)((Int)m_nextMoodCheckTime + GameLogicRandomValue(-halfRate, halfRate));
			m_randomlyOffsetMoodCheck = FALSE;
		}
	}

	// Use Guard Outer, which typically corresponds to the total range
	// (CustomSageEngine, rules 4, r27 D D4-1 (b): the caller's radius for Red Alert 3's second scan, RA3FsmTable.cpp guardVictim)
	const char *aiFsmOld = CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD");
	const Bool rauChooserNew = RA3Pathfinder::ra3Rules4Game() && !(aiFsmOld != nullptr && aiFsmOld[0] == '1');
	const Real baseVision = RA3TargetScan::vision(obj, AI_VISIONFACTOR_OWNERTYPE | AI_VISIONFACTOR_MOOD);
	const Real tplMult = rauChooserNew ? RA3VisionInfo::of(obj->getTemplate()).getScanMultiplier() : 1.0f;
	Real rangeToFindWithin = ra3ScanRadius > 0.0f ? ra3ScanRadius
		: (baseVision * (tplMult > 1.0f ? tplMult : 1.0f));

	if (rangeToFindWithin <= 0.0f)
		return nullptr;

	//If we are contained by an object, add it's bounding radius so that large buildings can auto acquire everything in
	//outer ranges. Calculating this from the center is bad... although this code makes it possible to acquire a target
	//outside of range, but in that case, it'll just fail and continue.
	const Object *container = obj->getContainedBy();
	if( container )
	{
		rangeToFindWithin += container->getGeometryInfo().getBoundingCircleRadius();
	}

	UnsignedInt moodMatrixVal = getMoodMatrixValue();
	if ((moodMatrixVal & MM_Controller_AI) && (moodMatrixVal & MM_Mood_Passive))
	{
		// (CustomSageEngine, Red Alert 3: HOLD_FIRE does not shoot back either)
		if (TheGlobalData->m_ra3Only)
			return nullptr;
		BodyModuleInterface *bmi = obj->getBodyModule();
		if (!bmi)
			return nullptr;

		//Kris: August 26, 2003
		//Do not allow units that healed me to get acquired! They are our friends!!!
		if( bmi->getLastDamageInfo()->in.m_damageType != DAMAGE_HEALING )
		{
			return TheGameLogic->findObjectByID(bmi->getLastDamageInfo()->in.m_sourceID);
		}
	}
	UnsignedInt flags = AI::CAN_ATTACK;
	if (TheAI->getAiData()->m_attackUsesLineOfSight) {
		if (obj->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT)) {
			flags |= AI::CAN_SEE;
		}
	}

	if (TheAI->getAiData()->m_attackIgnoreInsignificantBuildings) {
		flags |= AI::IGNORE_INSIGNIFICANT_BUILDINGS;
	}

	if( d->m_autoAcquireEnemiesWhenIdle & AAS_Idle_Attack_Buildings )
	{
		flags |= AI::ATTACK_BUILDINGS;
	}
	// CustomSageEngine (rules 4, the auto-acquire KindOf package; 836A80, E2) its chooser's CanAutoAcquireNonAutoAcquirable: the scan adds
	// no NOT_AUTOACQUIRABLE filter at all (the hunts and the guard-retaliate's look do: 8361E0 / 8058D0 do not read it)
	if( ra3Data != nullptr && ra3Data->m_ra3CanAutoAcquireNonAutoAcquirable && PartitionFilterRA3AutoAcquire::appliesTo( obj ) )
		flags |= AI::ATTACK_BUILDINGS;

	// if we're called by AI, and are human controlled, then our AI will not
	// allow us to pursue the target. therefore, we should ensure that we only
	// look for targets that are already within attack range (as opposed to vision range).
	// (CustomSageEngine, Red Alert 3: by the stance, for every player's units: only HOLD_POSITION stays within its range;
	// GUARD and AGGRESSIVE go after what they see: setRA3Stance)
	// (CustomSageEngine, rules 4, r27 D D4-1 (b): not with the second scan's radius: 80E700 tests no weapon range)
	if (TheGlobalData->m_ra3Only ? (calledByAI && m_unitStance == UNIT_STANCE_HOLD_POSITION && ra3ScanRadius <= 0.0f && !(rauChooserNew && ra3Data != nullptr && ra3Data->m_ra3CheckVisionRange))
			: (calledByAI && obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN))
	{
		flags |= AI::WITHIN_ATTACK_RANGE;
	}

	// Instead of shroud affecting the ability to attack, it affects the ability to target.
	// The same checks apply as the old WeaponSet check (now commented out, search for getShroudedStatus)
	if( calledByAI &&
			obj->getControllingPlayer() &&
			obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN
		)
	{
		flags |= AI::UNFOGGED;
	}

	// CustomSageEngine (rules 4, E254 12-14, TURRET_ARC_PICK) the turret's arc as one more candidate filter (TurretAI's idle look; nullptr: none);
	// and the AI's own look where it stands in for its turrets' choosers (its own CanPickDynamicTargets false: ra3MayPickDynamic lets it look
	// only for a turret; the guard / stance roots' scans, e254rk1: the Athena took a target behind it there): inside a turret's arc too
	// (80E250, E2). CSE_RA3_TURRET_ARC_PICK_OLD=1: none, as before
	PartitionFilterRA3ArcAny ra3ArcAny(obj);
	if (ra3Filter == nullptr && calledByAI && ra3Data != nullptr && !ra3Data->m_ra3CanPickDynamicTargets && RA3Pathfinder::ra3Rules4Game() &&
		!(CSE_LOGIC_ENV("CSE_RA3_TURRET_ARC_PICK_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_TURRET_ARC_PICK_OLD")[0] == '1'))
	{
		Bool arcs = FALSE;
		for (int t = 0; t < MAX_TURRETS; ++t)
			arcs = arcs || (m_turretAI[t] != nullptr && RA3TurretAI::of(m_turretAI[t])->ra3PicksInArc());
		if (arcs)
			ra3Filter = &ra3ArcAny;
	}
	const Bool useVisionRules = rauChooserNew && ra3Data != nullptr && (ra3 == nullptr || ra3->m_ra3ActiveScanTurret == nullptr) && !ra3Data->m_ra3VisionRules.empty() &&
		(ra3ScanRadius > 0.0f || tplMult > 1.0f);
	const Bool frontOnly = rauChooserNew && ra3Data != nullptr && (ra3 == nullptr || ra3->m_ra3ActiveScanTurret == nullptr) && ra3Data->m_ra3CanOnlyAttackTargetsInFront;
	PartitionFilterRA3ChooserGate ra3ChooserGate(obj, baseVision, useVisionRules, frontOnly, ra3Filter);
	PartitionFilter *finalFilter = (useVisionRules || frontOnly) ? &ra3ChooserGate : ra3Filter;
	const AttackPriorityInfo *priorities = getAttackInfo();
	const Bool none = priorities == nullptr || priorities == TheScriptEngine->getDefaultAttackInfo() || RA3TargetScan::ignoresPriorities();
	Object *newVictim = RA3TargetScan::on() && none
		? RA3TargetScan::findByItself(obj, rangeToFindWithin, flags, finalFilter)
		: TheAI->findClosestEnemy(obj, rangeToFindWithin, flags, priorities, finalFilter);

/*
DEBUG_LOG(("GNMT frame %d: %s %08lx (con %s %08lx) uses range %f, flags %08lx, %s finds %s %08lx",
	now,
	obj->getTemplate()->getName().str(),
	obj,
	container ? container->getTemplate()->getName().str() : "",
	container,
	rangeToFindWithin,
	flags,
	getAttackInfo() != nullptr && getAttackInfo() != TheScriptEngine->getDefaultAttackInfo() ? "ATTACKINFO," : "",
	newVictim ? newVictim->getTemplate()->getName().str() : "",
	newVictim
));
*/

	if (newVictim)
	{
		CRCDEBUG_LOG(("RA3AIUpdateInterface::getNextMoodTarget() - %d is attacking %d", obj->getID(), newVictim->getID()));
/*
srj debug hack. ignore.
Int ot = getTmpValue();
if (ot!=0&&now>ot&&now-ot<=4)
ot=ot;
setTmpValue(now);
*/
	}

	return newVictim;
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_ATTITUDE_OLD=1, and Command & Conquer 3's games: by Zero Hour's five moods
UnsignedInt RA3AIUpdateInterface::ra3OldMoodAdjustment( MoodMatrixAction action ) const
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
/// what an order to hunt came to, for the switches that bring the computer's old ways back (CSE_RA3_AI_HUNT_OLD, CSE_RA3_AI_RED_ALERT_OLD): the
/// nearest of what its player's enemies have (nearestHunted); CSE_RA3_HUNT_STATE_OLD=1: Zero Hour's AIHuntState
void RA3AIUpdateInterface::ra3OldHunt( CommandSourceType cmdSource )
{
	if (!getObject()->isMobile() || getObject()->isKindOf( KINDOF_PROJECTILE ))
		return;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HUNT_STATE_OLD");
	if (sageAIStates112() && !( old != nullptr && old[0] == '1' ))
	{
		const RA3AIPlayer *computer = RA3AIPlayer::of( getObject()->getControllingPlayer() );
		if (Object *target = computer != nullptr ? computer->nearestHunted( getObject() ) : nullptr)
			privateAttackObject( target, NO_MAX_SHOTS_LIMIT, cmdSource );
		return;
	}
	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_HUNT );
}
