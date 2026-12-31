// RA3TurretAIOld.inl -- a turret's own look for a target and its turn as they were before Red Alert 3's target record (837E90) and 80DE60: Command & Conquer 3's
// and Kane's Wrath's games, and the switches CSE_RA3_CHOOSER_OLD, CSE_RA3_TURRET_TURN_OLD and the older ones of the turn. Included at the end of RA3TurretAI.cpp

// CustomSageEngine (rules 4, E254 12-14, the fourth cycle's no. 4 TURRET_ARC_PICK: R51-58 = R51E-84, 80E250, E2) a Red Alert 3 game of rules 4,
// CSE_RA3_TURRET_ARC_PICK_OLD not 1, a turret with a MaxDeflection and no CanPickTargetsOutOfTurretAngle (the data: none)
static Bool ra3ArcPickOn( const RA3TurretAIData *data )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TURRET_ARC_PICK_OLD");
	return data->m_ra3Deflects && !data->m_ra3PickOutOfArc && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
// (E254, TURRET_ARC_PICK) the look's candidate filter (80E250: its base position, +0x38, from the body's facing, through 7F2940): inside an
// arc of the owner's turrets (RA3AIUpdateInterface::ra3AnyTurretInArc: its own, or a slot turret's, STAND-IN for the slot turrets' own looks)
class PartitionFilterRA3TurretArc : public PartitionFilter
{
public:
	PartitionFilterRA3TurretArc( const Object *owner ) : m_owner( owner ) { }
	virtual Bool allow( Object *other ) override
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(m_owner);
		return ai == nullptr || ai->ra3AnyTurretInArc( ThePartitionManager->getRelativeAngle2D( m_owner, other->getPosition() ) );
	}
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3TurretArc"; }
#endif
private:
	const Object *m_owner;
};

/// (E267) CSE_RA3_SLOT_TURRET_LOG=1 (E254's): [slotturret] lines (prints only)
static Bool ra3E267Log()
{
	static const Bool on = getenv( "CSE_RA3_SLOT_TURRET_LOG" ) != nullptr && getenv( "CSE_RA3_SLOT_TURRET_LOG" )[0] == '1';
	return on;
}
/// (E267, SCAN) its own look's candidates: inside this turret's arc (80E250; a turret with a MaxDeflection and no
/// CanPickTargetsOutOfTurretAngle)
class PartitionFilterRA3OwnTurretArc : public PartitionFilter
{
public:
	PartitionFilterRA3OwnTurretArc( const RA3TurretAI *turret ) : m_turret( turret ) { }
	virtual Bool allow( Object *other ) override
	{
		return !m_turret->ra3PicksInArc() ||
			m_turret->isRA3InArc( ThePartitionManager->getRelativeAngle2D( m_turret->getOwner(), other->getPosition() ) );
	}
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3OwnTurretArc"; }
#endif
private:
	const RA3TurretAI *m_turret;
};

//----------------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets")
/// 1 DROP (835610, R52TB-2 / R52A-44, E1 + E2 + E3 t52b): each frame the AI's assigned target is the turret's unless its chooser has
///   CanAcquireDynamicIfAssignedOutOfRange and the target fails 7FE210 (ra3AssignedInReach): then none (+0xA0 = 1, "its own"), the
///   turret goes Hold -> Recenter -> Idle -> IdleScan (its draws as any idle turret's) and may look for itself (2); back in reach:
///   the assigned one again, the next update. Asked each frame while it has an assigned target (the turret wakes for it).
/// 2 SCAN (R52A-22 / -23, R52TB-4, E1 + E2 + E3): its own look every trunc(15 x IdleScanDelay) + 1 frames of the original's 15 a
///   second, the first at the owner's ID mod that; a slot turret whenever it holds no assigned target (the unit attacking, moving or
///   idle), the first turret only while its assigned target is given up (idle, its look is RA3TurretAIIdleState's, as before); not
///   while the owner has SPECIALABILITY_ACTIVE (status 73) unless ActiveWhenPerformingSpecialAbility (6FB7A0). What it holds of its
///   own is kept while alive, in its arc and in a weapon's range, looked at when the look is due (R52TB-2's "replaced at the rescan").
/// STAND-INS: the look is the unit's (AIUpdateInterface::getNextMoodTarget, not by the AI: no timer of the unit's, no stance) within
/// this turret's longest weapon range and its arc (836A80 per turret not rebuilt; ReacquireDelay / StartupDelay not used); the
/// timer's phase counts from the turret's first step that needs it, not from the object's first update, and stands still while not
/// needed (the first turret); IS_USING_ABILITY stops the look whatever ActiveWhenPerformingSpecialAbility (getNextMoodTarget's
/// own test: the Aircraft Carrier's turret, the data's one true)
UnsignedInt RA3TurretAI::ra3TargetStepOld( UnsignedInt now )
{
	Object *owner = getOwner();
	UnsignedInt wake = 0;
	const Bool drop = m_data->m_ra3DynOutOfRange && ra3DropOn();
	if (!drop)
		m_ra3Dropped = FALSE;
	else if (m_ra3Assigned != INVALID_ID)
	{
		Object *as = TheGameLogic->findObjectByID( m_ra3Assigned );
		if (as == nullptr || as->isEffectivelyDead())
		{
			m_ra3Assigned = INVALID_ID;
			m_ra3Dropped = FALSE;
		}
		else
		{
			const Bool in = ra3AssignedInReach( as );
			Object *goal = m_target == TARGET_OBJECT ? m_turretStateMachine->getGoalObject() : nullptr;
			if (in)
			{
				if ((goal != as || m_ra3OwnHeld) && ra3TakesTarget())
				{
					m_ra3OwnSet = TRUE;
					setTurretTargetObject( as, m_ra3AssignedForce );
					m_ra3OwnSet = FALSE;
					m_ra3OwnHeld = FALSE;
					if (ra3E267Log())
						fprintf( stderr, "[slotturret] f%u %u %s turret %d: its assigned target %u in reach again: taken (835610)\n", now,
							(unsigned)owner->getID(), owner->getTemplate()->getName().str(), (int)m_whichTurret, (unsigned)as->getID() );
				}
				m_ra3Dropped = FALSE;
			}
			else
			{
				if (goal == as && !m_ra3OwnHeld)
				{
					m_ra3OwnSet = TRUE;
					setTurretTargetObject( nullptr, FALSE );
					m_ra3OwnSet = FALSE;
					if (ra3E267Log())
						fprintf( stderr, "[slotturret] f%u %u %s turret %d: its assigned target %u out of reach (the circle or its arc): given up (835610)\n",
							now, (unsigned)owner->getID(), owner->getTemplate()->getName().str(), (int)m_whichTurret, (unsigned)as->getID() );
				}
				m_ra3Dropped = TRUE;
				// (the calibration, 12-16) asked again each frame only while given up: the frame it is in reach again counts. While
				// held in reach the turret keeps its own sleep (its leaving is seen at its next update: only here, with
				// CSE_RA3_CHOOSER_OLD=1; 835610, the target record's, asks each frame), or its shots' frames move with the sleep (the Kirov's fourth bomb, bomb_fall_t24)
				wake = now + 1;
			}
		}
	}

	if (m_data->m_ra3ScanDelay < 0.0f || !ra3ScanOn() || m_target == TARGET_POSITION)
		return wake;
	Object *goal = m_target == TARGET_OBJECT ? m_turretStateMachine->getGoalObject() : nullptr;
	if (goal != nullptr && goal->isEffectivelyDead())
		goal = nullptr;
	const Bool own = goal != nullptr && m_ra3OwnHeld;
	const RA3AIUpdateInterface *ownerAi = RA3AIUpdateInterface::of(owner);
	const Bool abilityActiveNew = ra3AbilityActiveOn();
	const Bool carrierMainIndependent = !isRA3SlotTurret() && abilityActiveNew && m_data->m_ra3ActiveInAbility &&
		ownerAi != nullptr && !ownerAi->ra3HullCanPickDynamicTargets();
	const Bool rauMainIndependent = !isRA3SlotTurret() && ownerAi != nullptr &&
		RA3AIUpdateInterface::rauMultiTurretOn( owner );
	if ((isRA3SlotTurret() || rauMainIndependent || carrierMainIndependent) ? ( goal != nullptr && !own ) : !m_ra3Dropped)
		return wake;
	AIUpdateInterface *ai = owner->getAIUpdateInterface();
	if (abilityActiveNew)
	{
		// CustomSageEngine (rules 4, Route 1 R1-2 TURRET_ABILITY_ACTIVE: 0x837E90 -> 0x7FE520 -> 0x6FB7A0, E1 + E2; closes E267-D5 & E267-D11):
		// 1) HOLD_FIRE (+159) bars the turret chooser unless owner has MODELCONDITION_ATTACK_MOVING (MC 153).
		// 2) 0x6FB7A0 bars while status 73 SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING is active unless ActiveWhenPerformingSpecialAbility.
		// 3) NO_ATTACK (bit 5) bars always; NO_AUTO_ACQUIRE (bit 25) bars only when *(this+36)==0 (!own).
		// 4) While barred, 0x837E90 clears own target and freezes the scan timer without consuming period.
		const Bool holdFireBarred = ai != nullptr && RA3AIUpdateInterface::fromAI(ai)->isHoldFireStance() &&
			!(owner->getDrawable() != nullptr && owner->getDrawable()->getModelConditionFlags().test( MODELCONDITION_ATTACK_MOVING ));
		const Bool abilityBarred = !m_data->m_ra3ActiveInAbility &&
			(RA3WeaponStatuses::isOn( owner, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" ) ||
			 owner->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) ||
			 RA3WeaponStatuses::isOn( owner, "SPECIALABILITY_ACTIVE" ));
		const Bool statusBarred = owner->testStatus( OBJECT_STATUS_NO_ATTACK ) ||
			(!own && RA3WeaponStatuses::isOn( owner, "NO_AUTO_ACQUIRE" )) || !RA3Visibility::looksForTargets( owner );
		if (holdFireBarred || abilityBarred || statusBarred)
		{
			if (own)
			{
				m_ra3OwnSet = TRUE;
				setTurretTargetObject( nullptr, FALSE );
				m_ra3OwnSet = FALSE;
			}
			if (m_ra3ScanFrozenSince == ~0u)
				m_ra3ScanFrozenSince = now;
			return wake;
		}
		if (m_ra3ScanFrozenSince != ~0u)
		{
			if (m_ra3ScanNext != 0 && now > m_ra3ScanFrozenSince)
				m_ra3ScanNext += (now - m_ra3ScanFrozenSince);
			m_ra3ScanFrozenSince = ~0u;
		}
	}
	const UnsignedInt scale = LOGICFRAMES_PER_SECOND > 15 ? (UnsignedInt)( LOGICFRAMES_PER_SECOND / 15 ) : 1u;
	const UnsignedInt period15 = (UnsignedInt)( m_data->m_ra3ScanDelay * 15.0f ) + 1u;
	if (m_ra3ScanNext == 0)
		m_ra3ScanNext = now + ( (UnsignedInt)owner->getID() % period15 ) * scale;
	if (now >= m_ra3ScanNext)
	{
		m_ra3ScanNext = now + period15 * scale;
		Real range = 0.0f;
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		{
			const Weapon *w = owner->getWeaponInWeaponSlot( (WeaponSlotType)i );
			if (w != nullptr && ra3OwnsSlot( (WeaponSlotType)i ) && w->getAttackRange( owner ) > range)
				range = w->getAttackRange( owner );
		}
		auto reaches = [this, owner]( const Object *o )
		{
			for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
			{
				const Weapon *w = owner->getWeaponInWeaponSlot( (WeaponSlotType)i );
				if (w != nullptr && ra3OwnsSlot( (WeaponSlotType)i ) && w->isWithinAttackRange( owner, o ))
					return true;
			}
			return false;
		};
		const Bool barred = abilityActiveNew ? FALSE :
			( ( !m_data->m_ra3ActiveInAbility && RA3WeaponStatuses::isOn( owner, "SPECIALABILITY_ACTIVE" ) ) ||
			  ( ai != nullptr && RA3AIUpdateInterface::fromAI(ai)->isHoldFireStance() ) );
		const Bool keep = own && !barred && reaches( goal ) &&
			( !ra3PicksInArc() || isRA3InArc( ThePartitionManager->getRelativeAngle2D( owner, goal->getPosition() ) ) );
		if (own && !keep)
		{
			m_ra3OwnSet = TRUE;
			setTurretTargetObject( nullptr, FALSE );
			m_ra3OwnSet = FALSE;
		}
		if (!keep && !barred && ai != nullptr && range > 0.0f && ra3TakesTarget())
		{
			const char *aiFsmOld = CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD");
			const Bool rulesNew = !(aiFsmOld != nullptr && aiFsmOld[0] == '1');
			Real scanRange = range;
			if (rulesNew && m_data->m_ra3CheckVisionRange)
			{
				const Real vis = owner->getVisionRange() * (m_data->m_ra3VisionMult > 1.0f ? m_data->m_ra3VisionMult : 1.0f);
				if (vis > scanRange)
					scanRange = vis;
			}
			PartitionFilterRA3OwnTurretArc arc( this );
			if (RA3AIUpdateInterface *ra3ScanAi = RA3AIUpdateInterface::fromAI(ai))
				ra3ScanAi->ra3SetActiveTurretScan( this, (rulesNew || abilityActiveNew) && m_data->m_ra3ActiveInAbility, rulesNew ? m_data->m_ra3CompareList.str() : nullptr );
			Object *enemy = ai->getNextMoodTarget( FALSE, FALSE, scanRange, &arc );
			if (RA3AIUpdateInterface *ra3ScanAi = RA3AIUpdateInterface::fromAI(ai))
				ra3ScanAi->ra3SetActiveTurretScan( nullptr, FALSE, nullptr );
			if (enemy != nullptr && !enemy->isEffectivelyDead() && (reaches( enemy ) || (rulesNew && m_data->m_ra3CheckVisionRange)))
			{
				m_ra3OwnSet = TRUE;
				setTurretTargetObject( enemy, FALSE );
				m_ra3OwnSet = FALSE;
				if (!isRA3SlotTurret())
				{
					owner->chooseBestWeaponForTarget( enemy, PREFER_MOST_DAMAGE, CMD_FROM_AI );
					m_targetWasSetByIdleMood = true;
				}
				if (ra3E267Log())
					fprintf( stderr, "[slotturret] f%u %u %s turret %d: its own look takes %u %s (range %.1f)\n", now, (unsigned)owner->getID(),
						owner->getTemplate()->getName().str(), (int)m_whichTurret, (unsigned)enemy->getID(),
						enemy->getTemplate()->getName().str(), range );
			}
		}
	}
	if (wake == 0 || m_ra3ScanNext < wake)
		wake = m_ra3ScanNext > now ? m_ra3ScanNext : now + 1;
	return wake;
}

//----------------------------------------------------------------------------------------------------------
/// before TURRET_TURN: the turn from its parent's angle, by way of its natural one
Bool RA3TurretAI::turnOwnAngle(Real desiredAngle, Real rateModifier, Real relThresh)
{
	const Bool wasThere = fabs( m_angle - normalizeAngle( desiredAngle ) ) <= relThresh;
	Bool leftwards = normalizeAngle( desiredAngle - m_angle ) < 0.0f;
	const Real before = m_angle;
	const Bool there = turnAngle( desiredAngle, rateModifier, relThresh );
	// (80DE60, E1) by the turn just made: at the end of its arc that is not the way to the angle asked for. CSE_RA3_TURRET_SWING_OLD=1: that one
	if (there && !Sage::tiberiumGame() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_TURRET_SWING_OLD" ) ))
		leftwards = normalizeAngle( m_angle - before ) < 0.0f;
	if (there)
	{
		const Real swing = rateModifier < 1.0f ? m_data->m_ra3HaltJiggle : 0.0f;
		m_ra3Jiggle = leftwards && !wasThere ? -swing : swing;
	}
	return there;
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::turnAngle(Real desiredAngle, Real rateModifier, Real relThresh)
{
	desiredAngle = normalizeAngle(desiredAngle);

	if (ra3TurretAlignedOn() && fabs(m_angle - desiredAngle) <= relThresh)	// (80DE60: there already)
		return TRUE;

	// CustomSageEngine (S3-2, Red Alert 3's MaxDeflection*): it turns only within its range about its natural angle, never through
	// the rest (the long way round when need be); a goal out of range: the nearest end, or its natural angle when it
	// recenters out of range (RecenterWhenOutOfTurnRange). Aligned only on the goal itself.
	// CustomSageEngine (rules 4, E267 12-16, TURRET_SHORT_WAY: R52TB-17, E3 t52b: the Athena's turret from -86 to 101 degrees went -110, -134,
	// -158, 178, 154, 130, 106, 101: behind, outside its arc; 80DE60 keeps only the goal angle in the arc) the comment above is the
	// HEAD's way (R51C-29-4's "the turn stays inside the arc": overturned); new: the goal as below, the turn the short way round the
	// circle from where it is. CSE_RA3_TURRET_SHORT_WAY_OLD=1: as before
	if (m_data->m_ra3Deflects)
	{
		const Real natural = getNaturalTurretAngle();
		const Real lo = -m_data->m_ra3DeflectionCW, hi = m_data->m_ra3DeflectionACW;
		Real cur = normalizeAngle(m_angle - natural);
		if (cur < lo) cur = lo;
		if (cur > hi) cur = hi;
		Real goal = normalizeAngle(desiredAngle - natural);
		// (80DE60, E1) the two make a full circle: it has no ends. CSE_RA3_TURRET_FULL_ARC_OLD=1: it has
		const char *fullOld = CSE_LOGIC_ENV("CSE_RA3_TURRET_FULL_ARC_OLD");
		const Bool allRound = hi - lo >= 6.2831855f && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( fullOld != nullptr && fullOld[0] == '1' );
		if (!allRound && (goal < lo || goal > hi))
		{
			if (m_data->m_ra3RecenterOutOfRange)
				goal = 0.0f;
			else
				goal = (goal < lo) ? lo : hi;
		}
		const char *arcEndOld = CSE_LOGIC_ENV("CSE_RA3_TURRET_ARC_END_OLD");
		const Bool arcEnd = !( arcEndOld != nullptr && arcEndOld[0] == '1' ) && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
		const Real asked = normalizeAngle(desiredAngle - natural);
		Real aim = goal == asked ? desiredAngle : normalizeAngle(natural + goal);	// (80DE60: the angle asked for, or the end of its arc)
		if (arcEnd)
		{
			const Real parent = ra3ParentAngle(), body = normalizeAngle(desiredAngle + parent);
			const Real to = ra3GoalInArc(body, natural + parent, m_data->m_ra3DeflectionCW, m_data->m_ra3DeflectionACW, m_data->m_ra3RecenterOutOfRange);
			aim = to == body ? desiredAngle : to == normalizeAngle(natural + parent) ? normalizeAngle(natural) : normalizeAngle(to - parent);
			goal = normalizeAngle(aim - natural);
		}
		const Real origAngle = m_angle;
		const Real turnRate = getTurnRate() * rateModifier;
		const Bool ra3Short = ra3ShortWayOn();	// (E267 12-16, TURRET_SHORT_WAY)
		if (ra3Short)
			cur = normalizeAngle(m_angle - natural);	// where it is, in the arc or passing outside it
		const Real diff = ra3Short ? normalizeAngle(goal - cur) : goal - cur;
		if (fabs(diff) < turnRate)
		{
			cur = goal;
			getOwner()->clearModelConditionState(MODELCONDITION_TURRET_ROTATE);
		}
		else
		{
			cur += diff > 0 ? turnRate : -turnRate;
			getOwner()->setModelConditionState(MODELCONDITION_TURRET_ROTATE);
			m_playRotSound = true;
		}
		m_angle = arcEnd && fabs(diff) < turnRate ? aim : normalizeAngle(natural + cur);
		if( m_angle != origAngle )
			getOwner()->reactToTurretChange( m_whichTurret, origAngle, m_pitch );
		return fabs(arcEnd ? m_angle - aim : normalizeAngle(m_angle - desiredAngle)) <= relThresh;
	}

	// rotate turret back to zero angle
	Real origAngle = getTurretAngle();
	Real actualAngle = origAngle;
	Real turnRate = getTurnRate() * rateModifier;
	Real angleDiff = normalizeAngle(desiredAngle - actualAngle);

	// Are we close enough to the desired angle to just snap there?
	if (fabs(angleDiff) < turnRate)
	{
		// we are centered
		actualAngle = desiredAngle;

		getOwner()->clearModelConditionState(MODELCONDITION_TURRET_ROTATE);
	}
	else
	{
		if (angleDiff > 0)
			actualAngle += turnRate;
		else
			actualAngle -= turnRate;

		getOwner()->setModelConditionState(MODELCONDITION_TURRET_ROTATE);
		m_playRotSound = true;
	}

	m_angle = normalizeAngle(actualAngle);

	if( m_angle != origAngle )
		getOwner()->reactToTurretChange( m_whichTurret, origAngle, m_pitch );

	Bool aligned = fabs(m_angle - desiredAngle) <= relThresh;

	return aligned;
}

//----------------------------------------------------------------------------------------------------------
/** ANY_RANGE (833900, 833580, 833AA0, E1): the aiming asks for the range of the weapon in use alone, and is not over when that does not reach: whether a target is
	still one is its record's business. So this question is answered yes. Before (=1), Command & Conquer 3's and Kane's Wrath's: whether one of the turret's weapons
	reaches it; a target that is neither its AI's nor the record's is let go when none does */
Bool RA3TurretAI::friend_isAnyWeaponInRangeOf(const Object* o) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TURRET_ANY_RANGE_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		return TRUE;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		const Weapon *weapon = getOwner()->getWeaponInWeaponSlot( (WeaponSlotType)i );
		if (weapon != nullptr && isWeaponSlotOnTurret( (WeaponSlotType)i ) && weapon->isWithinAttackRange( getOwner(), o ))
			return TRUE;
	}
	return FALSE;
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAI::friend_checkForIdleMoodTarget()
{
	if (RA3TargetRecord::on())
		return;	// (838150: ra3TargetRecordStep)
	Object* obj = getOwner();
	AIUpdateInterface *ai = obj->getAIUpdateInterface();

	// This state is used internally some places, so we don't necessarily want to be looking for targets
	// Places that use AI_IDLE internally should set this to false in the constructor. jkmcd
	UnsignedInt moodAdjust = ai->getMoodMatrixActionAdjustment(MM_Action_Idle);
	if (moodAdjust & MAA_Affect_Range_IgnoreAll)
		return;
	// CustomSageEngine (rules 4, F8): an idle unit whose stance root is native (93 / 94 / 95; not GUARD: see
	// RA3AIUpdateInterface::ra3StanceRootNative) chooses its victim there
	// (7FDBF0 / 820700, the targeting module's stand-in lookRound) and its weapon set fires from there: the look below
	// (the idle's stand-in) stands aside. CSE_RA3_STANCE_ROOTS_OLD=1: as before
	if (TheGlobalData->m_ra3Only && ai->isIdle() && RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3StanceRootNative())
		return;

	// CustomSageEngine (rules 4, E254 12-14, SLOT_TURRET_AIM) a slot turret has no look of its own. STAND-IN: the original's every turret's chooser
	// scans on its own timer and its slot fires at what it finds, the unit not attacking (836A80 per turret, R51C-29-2, E1); ours: the AI's
	// one timer (getNextMoodTarget's) and the independent slots firing at the AI's victim only: its look would be the first turret's again.
	// The first turret's look takes what any turret's arc holds (TURRET_ARC_PICK below)
	// (E267 12-16, SCAN: R52A-22) the substitute above is gone with CSE_RA3_SLOT_TURRET_SCAN_OLD unset: a slot turret looks on its own
	// timer (ra3TargetStep) and its slot fires at what it found (RA3AIUpdateInterface::ra3FireSlotTurretsOwn); this look stays the first
	// turret's
	if (isRA3SlotTurret())
		return;
	if (ra3AbilityActiveOn() && !ra3AllowsFireInAbility())
		return;
	if (ra3AbilityActiveOn() && m_data->m_ra3ActiveInAbility && RA3AIUpdateInterface::fromAI(ai) != nullptr && !RA3AIUpdateInterface::fromAI(ai)->ra3HullCanPickDynamicTargets())
		return;

	// If we're supposed to attack based on mood, etc, then we will do so.
	// CustomSageEngine (rules 4, E254 12-14, the fourth cycle's no. 4 TURRET_ARC_PICK: R51-58 = R51E-84, 80E250, the turret chooser's candidate filter
	// (C5A2B8[3]; 80E28A +0x2A CanPickTargetsOutOfTurretAngle, 80E29A the candidate's base position through 7F2940), E2; 836A80 asks it per
	// candidate, E1) a turret with a MaxDeflection takes no candidate outside an arc: its own or, STAND-IN for their own looks, a slot
	// turret's (RA3AIUpdateInterface::ra3AnyTurretInArc: the Sickle's three and the Shogun's two cover all round, the Athena's / the Hydrofoil's
	// one does not); the guard / attack below as ever. CSE_RA3_TURRET_ARC_PICK_OLD=1: any, as before
	PartitionFilterRA3TurretArc ra3ArcFilter( obj );
	Object* enemy = ai->getNextMoodTarget( true, true, 0.0f, ra3ArcPickOn( m_data ) ? &ra3ArcFilter : nullptr );
	// CustomSageEngine (test9): a Red Alert 3 unit whose AI is idle takes what this look finds as its own target, as its AI's
	// idle state would (GUARD: guard-retaliate, else attack: AIIdleState::update). Since S3-2 the turrets update before
	// the machine, so this look came first and kept the target for the turret alone: the unit fired from where it stood
	// and never went after it (stancechange's g1). In test9.1 the original's idle Guardians fight as their stance says.
	// CSE_RA3_TURRET_IDLE_OLD=1: the turret's alone, as before
	const Bool turretIdleOld = CSE_LOGIC_ENV("CSE_RA3_TURRET_IDLE_OLD") && CSE_LOGIC_ENV("CSE_RA3_TURRET_IDLE_OLD")[0] == '1';
	// (its root has no 60 to go to: the turret alone, 837E90)
	const SageMachine *root = dynamic_cast<const SageMachine *>( ai->getRootStateMachine() );
	const Bool alone = root != nullptr && root->rowFor( RA3States::GUARD_RETALIATE ) == nullptr;
	if (enemy && !turretIdleOld && !alone && TheGlobalData->m_ra3Only && RA3StateMachine::usedFor(obj) && ai->isIdle())
	{
		if (RA3AIUpdateInterface::fromAI(ai)->getUnitStance() == RA3AIUpdateInterface::UNIT_STANCE_GUARD && !obj->isKindOf(KINDOF_IMMOBILE) && !obj->getContainedBy())
			ai->aiGuardRetaliate(enemy, obj->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
			ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		return;
	}
	if (enemy)
	{
		m_ra3OwnSet = TRUE;	// (E267 12-16) its own look's, not its AI's (setTurretTargetObject's note)
		setTurretTargetObject(enemy, FALSE);
		m_ra3OwnSet = FALSE;
		obj->chooseBestWeaponForTarget(enemy, PREFER_MOST_DAMAGE, CMD_FROM_AI);
		// set this magic flag to indicate that this was an independent attack-of-opportunity,
		// and we should check to see if out-of-range, and if so, nuke it
		m_targetWasSetByIdleMood = true;
	}
}
