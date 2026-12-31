// RA3StrafeAreaUpdateOld.inl: a strafing plane as it went before, moved by its module (CSE_RA3_STRAFE_FLIGHT_OLD=1, and one without a
// locomotor of its own). Part of RA3StrafeAreaUpdate.cpp

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E247 12-13, the third cycle's group 2 no. 18 (one) STRAFE_FIRE_FRAME, under STRAFE_DIVE: t50e FS (r50_trace_result-cont
	9, E3): C the plane asks its chooser, C+1 it enters state 2, C+2 790D80 fires (via 79BDE0, before the plane's state update), 10 / 10,
	also when its state 2 was over at C+1 (1673, 1675); ours (E246 D1 6, E3): fired in state 2's first update (C+1), 10 / 10) a game of
	rules 4 with CSE_RA3_STRAFE_DIVE_OLD and CSE_RA3_STRAFE_FIRE_FRAME_OLD unset. (E251 12-14: R51-06 = R51B-12, E1 + E2: the shot of C+2 goes
	79BDE0 -> 790D80, neither asks the range: handed at C (the range asked there), fired at C+2 without one, the original's; E247-D7 closed;
	its shot asks no range by SHOT_NORANGE's rule, Weapon::ra3ShotNoRangeOn) */
//-------------------------------------------------------------------------------------------------
/// (E259 12-14, round 51 made its frame the original's, comment only: R51-74 = R51TE-5, r51_trace_e 1-6, E3 10 / 10 + E2 799D0B-799D31: C
/// asks the chooser; C+1 state 2, its gate (w64b) reads 0: 799E90 hands the shot to the weapon's own machine once (6E0280); C+2 that machine
/// pre-fires (7AD3E0) and fires (7AD5F0 -> 79BDE0 -> 790D80) in one frame, before the plane's 799CC0: our hand at C+1 and shot at the start
/// of C+2 are that frame and that order; r50 D-cont's "the first frame barred by the gate" void. STAND-IN still: the temporary weapon
/// fires it, not the module's own weapon (+0x24))
static Bool ra3StrafeFireFrameOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_STRAFE_FIRE_FRAME_OLD");
	return RA3StrafeAreaUpdate::ra3DiveOn() && !(old != nullptr && old[0] == '1');
}

/// CustomSageEngine (rules 4, Route 1 R1-1 STRAFE_DIVE_FLIGHT: 0x6F6830 / 0x6F68D0 / 0x744BA0 / 0x6FAF10 + 0x799CC0+127 ShotsToFirePerFrame, E1 + E2)
static Bool ra3StrafeDiveFlightOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_STRAFE_DIVE_FLIGHT_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && RA3StrafeAreaUpdate::ra3DiveOn() && !(old != nullptr && old[0] == '1');
}

namespace
{
/// CustomSageEngine (rules 4, E212 12-08, 9-5) 713770 / 6DC2A0's reach of a weapon's template against a point dz above the shooter: AttackRange
/// less 5; when the shooter is at least RangeBonusMinHeight above it, plus RangeBonus and RangeBonusPerFoot for each foot beyond; 0
/// beyond RestrictedHeightRange or below 0 (Weapon::getRA3Reach's, without the owner's weapon bonus: a temporary weapon, STAND-IN)
Real ra3TemplateReach(const WeaponTemplate *w, Real dz)
{
	const Real minHeight = RA3WeaponTemplate::of(w).getRA3RangeBonusMinHeight();
	Real reach = w->getUnmodifiedAttackRange() - 5.0f;
	if (-dz >= minHeight)
		reach += RA3WeaponTemplate::of(w).getRA3RangeBonus() + (-dz - minHeight) * RA3WeaponTemplate::of(w).getRA3RangeBonusPerFoot();
	const Real restricted = RA3WeaponTemplate::of(w).getRA3RestrictedHeightRange();
	if ((restricted > 0.0f && fabsf(dz) > restricted) || reach < 0.0f)
		reach = 0.0f;
	return reach;
}
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::strafeOld(const Coord3D &center, const Coord3D &aim, Real dirX, Real dirY, Real height, Int index, const Coord3D *from)
{
	Object *obj = getObject();
	m_center = center;
	m_aim = aim;
	const Real len = sqrtf(dirX * dirX + dirY * dirY);
	m_dirX = len > 0.001f ? dirX / len : 1.0f;
	m_dirY = len > 0.001f ? dirY / len : 0.0f;
	m_height = height;
	m_index = index;
	m_fleeFrames = 0;
	// its locomotor's speed (a frame)
	m_speed = 0;
	if (AIUpdateInterface *ai = obj->getAI())
	{
		if (!ai->hasCurLocomotor())
			ai->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		m_speed = ai->getCurLocomotorSpeed();
	}
	if (m_speed <= 0.01f)
		m_speed = 5.0f;
	if (ra3StrafeDiveFlightOn() && getRA3StrafeAreaUpdateModuleData()->m_ra3DivingFloor > 0.0001f && m_height <= 0.0f)
	{
		RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(obj);
		RA3Locomotor *loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
		if (loco != nullptr && loco->getPreferredHeight() > 0.0f)
			m_height = loco->getPreferredHeight();
	}
	m_ra3Height = m_height;
	// CustomSageEngine (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.6; 740DF0 / 6F69C0, E1; CSE_RA3_SWEEP_PATHLINE_OLD) made
	// at `from` and sent at its point with FLEE_STRAIGHT_AHEAD: its way out's end where the line from there through its point
	// leaves the playable area (the original's 85BC70(+72, a = the start, b = P2)); without the bit the original's terrain +0x3C
	// (E0): as before
	// (E133 12-01, SWP12) only for the two-place path line's (s_ra3PathLineMade: rules 4, the switch not 1); the AI's one place
	// made as before goes as before
	m_ra3Flee = FALSE;
	if (from != nullptr && s_ra3PathLineMade && getRA3StrafeAreaUpdateModuleData()->m_ra3FleeStraightAhead)
		m_ra3Flee = ra3ClipRayToPlayable(&m_ra3FleeAt, *from, aim);
	m_phase = APPROACHING;
	obj->setOrientation(DETMATH_atan2f(m_dirY, m_dirX));
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** Its attack: its weapon at a target within Radius of the place (the chooser's, spread over the squad), or a random
	* point there; the weapon may be the plane itself (its dive) */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::attack()
{
	// CustomSageEngine (rules 4, E222 12-12, the 10' leftovers 10'-b TW1: r44_result_A (b) / r47_result_A-cont 5-3 (c), E1) its weapon is a state
	// weapon (6FE970 makes StrafeAreaUpdate's): the temporary one fired for it here draws as before (WeaponStore::RA3StateWeaponScope)
	const RA3WeaponTemplateStore::RA3StateWeaponScope ra3StateWeapon;
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	const WeaponTemplate *w = TheWeaponStore && !d->m_weaponName.isEmpty() ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr;
	// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE: 799BD0 -> 799CC0, E1) the dive way: its target now, its weapon from its next update
	if (ra3DiveOn())
	{
		ra3Attack(w);
		return;
	}
	if (!w)
	{
		m_phase = FLEEING;
		return;
	}
	// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER with CSE_RA3_STRAFE_DIVE_OLD=1) the seed's choice, fired at once as the HEAD's
	if (ra3ChooserOn())
	{
		Object *chosen = nullptr;
		Coord3D to = m_aim;
		ra3SeedChoice(to, chosen);
		to.z = groundUnder(to);
		RA3BezierProjectileUpdate *selfFly = RA3WeaponTemplate::of(w).isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of(obj) : nullptr;
		if (selfFly)
		{
			if (selfFly->launch(w, chosen, to))
			{
				m_phase = ATTACKED;
				return;
			}
		}
		else
			TheWeaponStore->createAndFireTempWeapon(w, obj, &to);
		m_phase = FLEEING;
		return;
	}
	// the targets: what the chooser takes (else the enemies) within Radius, nearest to the place first
	std::vector<Object *> targets;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&m_center, d->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || o->isKindOf(KINDOF_UNATTACKABLE) || o->testStatus(OBJECT_STATUS_MASKED))
			continue;
		const Bool takes = d->m_useTargetChooser && d->m_chooserFilter.isSet() ? d->m_chooserFilter.matches(o, obj)
		                                                                       : obj->getRelationship(o) == ENEMIES;
		if (takes)
			targets.push_back(o);
	}
	Object *victim = targets.empty() ? nullptr : targets[(size_t)(m_index < 0 ? 0 : m_index) % targets.size()];
	Coord3D at = m_aim;
	if (victim)
		at = *victim->getPosition();
	else if (d->m_randomPositionOnOverflow)
	{
		const Real a = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real r = GameLogicRandomValueReal(0.0f, d->m_radius);
		at = m_center;
		at.x += DETMATH_cosf(a) * r;
		at.y += DETMATH_sinf(a) * r;
	}
	at.z = groundUnder(at);
	// the plane itself (a kamikaze dive): its RA3BezierProjectileUpdate flies it there
	RA3BezierProjectileUpdate *self = RA3WeaponTemplate::of(w).isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of(obj) : nullptr;
	if (self)
	{
		if (self->launch(w, victim, at))
		{
			m_phase = ATTACKED;
			return;
		}
	}
	else
	{
		const Int shots = ra3StrafeDiveFlightOn() && d->m_ra3ShotsPerFrame > 1 ? d->m_ra3ShotsPerFrame : 1;
		for (Int s = 0; s < shots; ++s)
			TheWeaponStore->createAndFireTempWeapon(w, obj, &at);
	}
	m_phase = FLEEING;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE: 799BD0, E1) its Preattack frame the dive way: state 2 begins (where: m_ra3Start),
	* its target chosen (the seed's, CSE_RA3_STRAFE_CHOOSER_OLD unset; else the HEAD's, only with a weapon as the HEAD's) into its point
	* m_aim; it fires from its next update (ra3StrafeFrame) */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3Attack(const WeaponTemplate *w)
{
	Object *obj = getObject();
	m_ra3Start = *obj->getPosition();
	m_ra3Fired = FALSE;
	m_ra3FirePending = FALSE;	// (rules 4, E247 12-13)
	m_ra3Height = m_height;
	Object *victim = nullptr;
	if (ra3ChooserOn())
		ra3SeedChoice(m_aim, victim);
	else if (w)
		ra3HeadChoice(m_aim, victim);
	m_phase = RA3_STRAFING;
	if (ra3StrafeLog())
	{
		const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
		fprintf(stderr, "[ra3strafe] frame %u plane %u preattack at %.3f %.3f aim %.3f %.3f %.3f victim %u height %.3f pre %.3f radius %.3f"
				" min %.3f floor %.3f jitter %.3f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), m_ra3Start.x, m_ra3Start.y, m_aim.x,
				m_aim.y, m_aim.z, victim ? (unsigned)victim->getID() : 0u, m_height, d->m_preattackDistance, d->m_radius, d->m_ra3MinRadius,
				d->m_ra3DivingFloor, d->m_ra3JitterOffset);
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E212 12-08, 9-5) the HEAD's choice (attack()'s, the same draws), for the dive way with
	* CSE_RA3_STRAFE_CHOOSER_OLD=1 */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3HeadChoice(Coord3D &at, Object *&victim)
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	std::vector<Object *> targets;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&m_center, d->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || o->isKindOf(KINDOF_UNATTACKABLE) || o->testStatus(OBJECT_STATUS_MASKED))
			continue;
		const Bool takes = d->m_useTargetChooser && d->m_chooserFilter.isSet() ? d->m_chooserFilter.matches(o, obj)
																			   : obj->getRelationship(o) == ENEMIES;
		if (takes)
			targets.push_back(o);
	}
	victim = targets.empty() ? nullptr : targets[(size_t)(m_index < 0 ? 0 : m_index) % targets.size()];
	if (victim)
		at = *victim->getPosition();
	else if (d->m_randomPositionOnOverflow)
	{
		const Real a = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real r = GameLogicRandomValueReal(0.0f, d->m_radius);
		at = m_center;
		at.x += DETMATH_cosf(a) * r;
		at.y += DETMATH_sinf(a) * r;
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E247 12-13, STRAFE_FIRE_FRAME) E212's shot out of ra3StrafeFrame (its lines as they were, a return there TRUE here):
	at its point m_aim, TargetJitterOffset J above 0.0001 adding Random(0, J) - J / 2 to x, then to y (6F6780: two draws), z the water's
	or the ground's there; the plane itself (ProjectileSelf) launched there: TRUE (state ATTACKED); else a temporary weapon. The caller
	holds WeaponStore::RA3StateWeaponScope */
//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3StrafeShot(const WeaponTemplate *w)
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	Coord3D at = m_aim;
	Real jx = 0.0f, jy = 0.0f;
	if (d->m_ra3JitterOffset > 0.0001f)
	{
		const Real j = d->m_ra3JitterOffset;
		jx = GameLogicRandomValueReal(0.0f, j) - j * 0.5f;
		jy = GameLogicRandomValueReal(0.0f, j) - j * 0.5f;
		at.x += jx;
		at.y += jy;
	}
	Real water = 0.0f;
	at.z = TheTerrainLogic->isUnderwater(at.x, at.y, &water) ? water : groundUnder(at);
	m_ra3Fired = TRUE;
	if (ra3StrafeLog())
		fprintf(stderr, "[ra3strafe] frame %u plane %u fires %s at %.2f %.2f %.2f jitter %.3f %.3f\n", TheGameLogic->getFrame(),
				(unsigned)obj->getID(), w->getName().str(), at.x, at.y, at.z, jx, jy);
	RA3BezierProjectileUpdate *selfFly = RA3WeaponTemplate::of(w).isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of(obj) : nullptr;
	if (selfFly)
	{
		if (selfFly->launch(w, nullptr, at))
		{
			m_phase = ATTACKED;
			return TRUE;
		}
	}
	else
	{
		const Int shots = ra3StrafeDiveFlightOn() && d->m_ra3ShotsPerFrame > 1 ? d->m_ra3ShotsPerFrame : 1;
		for (Int s = 0; s < shots; ++s)
			TheWeaponStore->createAndFireTempWeapon(w, obj, &at);
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE: R48B-4 4; 799CC0, E1) state 2, a frame:
	*  - DivingFloor above 0.0001 (6F6830): the preferred height cos(d pi / (Preattack - Radius)) h + h + Floor, h = (its height -
	*    Floor) / 2, d its way in XY from where state 2 began. STAND-IN: logged, not flown (our plane keeps m_height; the original's
	*    locomotor going to its preferred height: E0); its height ours (m_height for the locomotor's +84 and its template's +72);
	*  - its weapon (STAND-IN: one shot, a temporary weapon: the data's planes have one, the kamikaze's clip of 1; ShotsToFirePerFrame
	*    not read) when its distance to its point is within (MinimumAttackRange - 5)^2 - 1 (0 when AIRBORNE_TARGET) .. (713770's reach
	*    - 5)^2 (in XY with UseCenterForRangeCheck, else in 3D: 558CC0, STAND-IN the positions'): at its point (not at a victim),
	*    TargetJitterOffset J above 0.0001 adding Random(0, J) - J / 2 to x, then to y (6F6780: two draws), z the water's or the
	*    ground's there; the plane itself (ProjectileSelf) is launched there (state ATTACKED);
	*  - its end: Radius beyond its distance to its point in XY, or (with its way out's end m_ra3FleeAt, the original's +72) nearer that
	*    than its point and past its point (its facing . (it - point) >= 0); STAND-IN: without that end only the first -> state 3 */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3StrafeFrame(const Coord3D &pos)
{
	// CustomSageEngine (rules 4, E222 12-12, the 10' leftovers 10'-b TW1: r44_result_A (b) / r47_result_A-cont 5-3 (c), E1) its weapon is a state
	// weapon (6FE970 makes StrafeAreaUpdate's): the temporary one fired for it here draws as before (WeaponStore::RA3StateWeaponScope)
	const RA3WeaponTemplateStore::RA3StateWeaponScope ra3StateWeapon;
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	const WeaponTemplate *w = TheWeaponStore && !d->m_weaponName.isEmpty() ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr;
	const Real dx = m_aim.x - pos.x, dy = m_aim.y - pos.y;
	const Real dist = sqrtf(dx * dx + dy * dy);
	if (d->m_ra3DivingFloor > 0.0001f)
	{
		const Real sx = pos.x - m_ra3Start.x, sy = pos.y - m_ra3Start.y;
		const Real h = (m_height - d->m_ra3DivingFloor) * 0.5f;
		m_ra3Height = DETMATH_cosf(sqrtf(sx * sx + sy * sy) * 3.1415927f / (d->m_preattackDistance - d->m_radius)) * h + h + d->m_ra3DivingFloor;
		if (ra3StrafeLog())
			fprintf(stderr, "[ra3strafe] frame %u plane %u dive %.3f at %.3f %.3f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), m_ra3Height,
					pos.x, pos.y);
	}
	if (w && !m_ra3Fired)
	{
		const Real dz = m_aim.z - pos.z;
		const Real reach = ra3TemplateReach(w, dz) - 5.0f;
		Real lo = w->getMinimumAttackRange() - 5.0f;
		if (lo < 0.0f)
			lo = 0.0f;
		lo = obj->testStatus(OBJECT_STATUS_AIRBORNE_TARGET) ? 0.0f : lo * lo;
		const Real d2 = RA3WeaponTemplate::of(w).isRA3UseCenterForRangeCheck() ? dx * dx + dy * dy : dx * dx + dy * dy + dz * dz;
		if (lo - 1.0f <= d2 && reach * reach >= d2)
		{
			// CustomSageEngine (rules 4, E247 12-13, STRAFE_FIRE_FRAME: t50e FS, E3) handed now, fired at the start of its next update (update:
			// m_ra3FirePending); CSE_RA3_STRAFE_FIRE_FRAME_OLD=1: fired now (E212's)
			if (ra3StrafeFireFrameOn())
			{
				m_ra3Fired = TRUE;
				m_ra3FirePending = TRUE;
				if (ra3StrafeLog())
					fprintf(stderr, "[ra3strafe] frame %u plane %u hands %s at %.2f %.2f (fired from its next update)\n", TheGameLogic->getFrame(),
						(unsigned)obj->getID(), w->getName().str(), m_aim.x, m_aim.y);
			}
			else
			{
				// (E251 12-14, SHOT_NORANGE) CSE_RA3_STRAFE_FIRE_FRAME_OLD=1: this shot tests the range as the HEAD's (Weapon::RA3KeepRangeScope)
				const RA3Weapon::RA3KeepRangeScope ra3KeepRange(TRUE);
				if (ra3StrafeShot(w))
					return;
			}
		}
	}
	Bool leave = d->m_radius > dist;
	if (!leave && m_ra3Flee)
	{
		const Real fx = pos.x - m_ra3FleeAt.x, fy = pos.y - m_ra3FleeAt.y;
		leave = dist * dist > fx * fx + fy * fy && m_dirX * (pos.x - m_aim.x) + m_dirY * (pos.y - m_aim.y) >= 0.0f;
	}
	if (leave)
	{
		m_ra3PullStart = pos;
		m_phase = RA3_PULLING_UP;
		if (ra3StrafeLog())
			fprintf(stderr, "[ra3strafe] frame %u plane %u state 3 at %.2f %.2f dist %.3f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
					pos.x, pos.y, dist);
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE: R48B-4 5; 710E30 / 6F68D0, E1) state 3, a frame: H its height (ours m_height), F its
	* DivingFloor (none: H), d its way in XY from where state 3 began, L = Radius - MinRadius: F + (H - F) / 2 + cos((d / L + 1) pi)
	* (H - F) / 2; within 1 of H, or d beyond L: state 4; else that is its preferred height (logged only, STAND-IN as state 2's). Also
	* state 4 when it is more than PreattackDistance from its point (3D), within Radius of its way out's end (m_ra3FleeAt; STAND-IN:
	* without one not asked) or its locomotor's speed 0.1 or less (ours: never). State 4 (710F00) restores its height at its next
	* update (RA3_PULLED), then it flies on as before (FLEEING) */
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3PullFrame(const Coord3D &pos)
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	const Real top = m_height;
	const Real low = d->m_ra3DivingFloor > 0.0001f ? d->m_ra3DivingFloor : top;
	const Real sx = pos.x - m_ra3PullStart.x, sy = pos.y - m_ra3PullStart.y;
	const Real way = sqrtf(sx * sx + sy * sy);
	const Real span = d->m_radius - d->m_ra3MinRadius;
	Bool done = span <= 0.0f;
	if (!done)
	{
		const Real h = low + (top - low) * 0.5f + DETMATH_cosf((way / span + 1.0f) * 3.1415927f) * ((top - low) * 0.5f);
		done = fabsf(top - h) < 1.0f || way > span;
		if (!done)
			m_ra3Height = h;
	}
	const Real ax = pos.x - m_aim.x, ay = pos.y - m_aim.y, az = pos.z - m_aim.z;
	if (ax * ax + ay * ay + az * az > d->m_preattackDistance * d->m_preattackDistance)
		done = TRUE;
	if (m_ra3Flee)
	{
		const Real fx = m_ra3FleeAt.x - pos.x, fy = m_ra3FleeAt.y - pos.y;
		if (d->m_radius > sqrtf(fx * fx + fy * fy))
			done = TRUE;
	}
	if (ra3StrafeLog())
		fprintf(stderr, "[ra3strafe] frame %u plane %u pull %.3f way %.3f%s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), m_ra3Height,
				way, done ? " state 4" : "");
	if (done)
		m_phase = RA3_PULLED;
}
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3StrafeAreaUpdate::updateOld()
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	if (m_phase == IDLE || m_phase == ATTACKED || m_phase == DONE || obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	Coord3D pos = *obj->getPosition();
	const Int ra3PhaseNow = m_phase;	// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE) state 2 from the update after the Preattack frame
	// CustomSageEngine (rules 4, E259 12-14, STRAFE_SQUAD: R51TE-3, E3) a squad's plane (ra3SquadStart): this update's step min(n / 8, 1) of its
	// speed, n its steps with this one (13.333: 1.667, 3.333 ... from the eighth 13.333); else (and =1) its speed, as before
	Real speed = m_speed;
	if (m_ra3Steps < 8)
	{
		++m_ra3Steps;
		speed = m_speed * (Real)m_ra3Steps / 8.0f;
		if (ra3StrafeLog())
			fprintf(stderr, "[ra3strafe] frame %u plane %u squad step %d: %.3f at %.2f %.2f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
				m_ra3Steps, speed, pos.x, pos.y);
	}
	// CustomSageEngine (rules 4, E247 12-13, STRAFE_FIRE_FRAME: t50e FS, E3: 790D80 at C+2 before the plane's state update, also with its state 2
	// over) the shot handed in its last update
	if (m_ra3FirePending)
	{
		m_ra3FirePending = FALSE;
		const RA3WeaponTemplateStore::RA3StateWeaponScope ra3StateWeapon;
		const WeaponTemplate *w = TheWeaponStore && !d->m_weaponName.isEmpty() ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr;
		if (w && ra3StrafeShot(w))
			return UPDATE_SLEEP_FOREVER;
	}
	if (m_phase == APPROACHING)
	{
		const Real dx = m_aim.x - pos.x, dy = m_aim.y - pos.y;
		const Real dist = sqrtf(dx * dx + dy * dy);
		if (dist <= d->m_preattackDistance || dist <= speed)
		{
			attack();
			if (m_phase == ATTACKED)
				return UPDATE_SLEEP_FOREVER;
		}
	}
	// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE) the original's states 2, 3 and 4 (entered only the dive way)
	if (ra3PhaseNow == RA3_STRAFING)
	{
		ra3StrafeFrame(pos);
		if (m_phase == ATTACKED)
			return UPDATE_SLEEP_FOREVER;
	}
	else if (ra3PhaseNow == RA3_PULLING_UP)
		ra3PullFrame(pos);
	else if (ra3PhaseNow == RA3_PULLED)
	{
		m_ra3Height = m_height;
		m_phase = FLEEING;
		if (ra3StrafeLog())
			fprintf(stderr, "[ra3strafe] frame %u plane %u state 4 height %.3f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), m_ra3Height);
	}
	// CustomSageEngine (rules 4, E133 12-01, BTN-2's logic half) on its way out with its end (strafe's m_ra3Flee): there this frame (its
	// step reaches it) -> put there and taken away (STAND-IN: the original's after it reaches its flee point E0)
	if (m_phase == FLEEING && m_ra3Flee)
	{
		const Real ahead = (m_ra3FleeAt.x - pos.x) * m_dirX + (m_ra3FleeAt.y - pos.y) * m_dirY;
		if (ahead <= speed)
		{
			pos.x = m_ra3FleeAt.x;
			pos.y = m_ra3FleeAt.y;
			pos.z = groundUnder(pos) + m_height;
			obj->setPosition(&pos);
			m_phase = DONE;
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_FOREVER;
		}
	}
	// straight on (at its point, then past it)
	pos.x += m_dirX * speed;
	pos.y += m_dirY * speed;
	if (ra3StrafeDiveFlightOn() && d->m_ra3DivingFloor > 0.0001f)
	{
		// CustomSageEngine (rules 4, Route 1 R1-1 STRAFE_DIVE_FLIGHT: 0x6F6830 / 0x6F68D0 -> 0x744BA0 -> 0x6FAF10, E1 + E2):
		// base is surface-relative (ground or water surface above it, 0x6FAE90); goal damped by PreferredHeightDamping,
		// then stepped via 0x6FAF10 (AlliedSatelliteSweepShroudRevealer DivingFloor=50, PreferredHeight=200, Damping=0.1).
		Real base = groundUnder(pos);
		Real water = 0.0f;
		if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &water) && water > base)
			base = water;
		const Real desiredH = (m_phase == RA3_STRAFING || m_phase == RA3_PULLING_UP) ? m_ra3Height : m_height;
		RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(obj);
		RA3Locomotor *loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
		const Real damping = (loco != nullptr && obj->testStatus(OBJECT_STATUS_AIRBORNE_TARGET) &&
			loco->getLocomotorTemplate() != nullptr && loco->getLocomotorTemplate()->getRA3LookAheadMult() != 0.0f)
			? loco->getPreferredHeightDamping() : 1.0f;
		const Real goal = pos.z + (base + desiredH - pos.z) * damping;
		const Real step = loco ? ra3Step6FAF10(goal - pos.z, loco->getRA3TakeOffAndLandingSpeed(),
			loco->getRA3TakeOffAndLandingSlowDownDelta(), loco->getRA3TakeOffAndLandingSlowDownTime(),
			loco->getRA3TakeOffAndLandingEasing()) : (goal - pos.z);
		pos.z += step;
		if (PhysicsBehavior *physics = obj->getPhysics())
		{
			physics->scrubVelocity2D(0.0f);
			physics->scrubVelocityZ(0.0f);
		}
	}
	else
	{
		pos.z = groundUnder(pos) + m_height;
	}
	obj->setPosition(&pos);
	obj->setOrientation(DETMATH_atan2f(m_dirY, m_dirX));
	// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE) off the map in states 2 / 3: taken away as when it flees (STAND-IN: the original's
	// goes on by its AI's move to its way out's end)
	if (m_phase >= RA3_STRAFING)
	{
		Region3D ext;
		TheTerrainLogic->getExtent(&ext);
		if (pos.x < ext.lo.x || pos.y < ext.lo.y || pos.x > ext.hi.x || pos.y > ext.hi.y)
		{
			m_phase = DONE;
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_FOREVER;
		}
	}
	if (m_phase == FLEEING)
	{
		Region3D ext;
		TheTerrainLogic->getExtent(&ext);
		const Bool off = pos.x < ext.lo.x || pos.y < ext.lo.y || pos.x > ext.hi.x || pos.y > ext.hi.y;
		if (off || ++m_fleeFrames > 60 * LOGICFRAMES_PER_SECOND)
		{
			m_phase = DONE;
			TheGameLogic->destroyObject(obj);
			return UPDATE_SLEEP_FOREVER;
		}
	}
	return UPDATE_SLEEP_NONE;
}
