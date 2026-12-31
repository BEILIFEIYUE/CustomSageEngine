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

// RA3PhysicsBehaviorOld.inl -- RA3PhysicsBehavior's old update and its collisions: forces, velocity, frictions (RA3PhysicsOldSteps). For
// CSE_RA3_PHYS_UPDATE_OLD=1 and Command & Conquer 3's dead in the air (ra3FallsAsBefore); the collisions for Command & Conquer 3's games and
// CSE_RA3_COLLIDE_OLD=1. Red Alert 3's own come here with neither. Included by RA3PhysicsBehavior.cpp

static const Real RA3_STUN_RELIEF_EPSILON = 0.5f;

static Bool ra3StopDriftOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STOP_DRIFT_OLD");
	return v != nullptr && v[0] == '1';
}

static Bool ra3TimedHeldMoves(const Object *obj)
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_JUSTBUILT_HELD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1') && obj->getDisabledUntil(DISABLED_HELD) != FOREVER &&
		   obj->getContainedBy() == nullptr && obj->getDrawable() != nullptr &&
		   obj->getDrawable()->getModelConditionFlags().test(MODELCONDITION_JUST_BUILT);
}

static Bool ra3StopKeepOn(Object *obj)
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STOP_KEEP_OLD");
	if (v != nullptr && v[0] == '1')
		return FALSE;
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	return ai != nullptr && ai->getPath() == nullptr;
}

inline Bool isRA3VerySmall3D(const Coord3D &v)
{
	const Real THRESH = 0.01f;
	return (fabs(v.x) < THRESH && fabs(v.y) < THRESH && fabs(v.z) < THRESH);
}

static Bool ra3PerpsLogicallyEqual(Real perpOne, Real perpTwo)
{
	const Real PERP_RANGE = 0.15f;
	return fabs(perpOne - perpTwo) <= PERP_RANGE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3PhysicsBehavior::ra3OldUpdate()
{
	USE_PERF_TIMER(RA3PhysicsBehavior)
	UnitTrace::PhysScope unitTraceScope(this, getObject());

	ra3CrushTimer();
	if (m_flight != nullptr && (m_flight->descendActive || m_flight->flungWaiting || m_flight->straightFlight))
		return ra3SpecialFlightUpdate();
	if (m_flight != nullptr && !m_flight->pts.empty())
		return ra3FlightUpdate();

	Object *obj = getObject();
	const RA3PhysicsBehaviorModuleData *d = getRA3PhysicsBehaviorModuleData();
	Bool airborneAtStart = obj->isAboveTerrain();
	Real activeVelZ = 0;
	Coord3D bounceForce;
	Bool gotBounceForce = false;

	DEBUG_ASSERTCRASH(!getFlag(IS_IN_UPDATE), ("impossible"));
	setFlag(IS_IN_UPDATE, true);

	if (!getFlag(UPDATE_EVER_RUN))
		setFlag(WAS_AIRBORNE_LAST_FRAME, airborneAtStart);

	Coord3D prevPos = *obj->getPosition();
	m_prevAccel = m_accel;
	m_motiveAccel.zero();
	static const Bool projLog = getenv("CSE_RA3_PROJLOG") != nullptr;
	if (projLog && obj->isKindOf(KINDOF_PROJECTILE))
		fprintf(stderr, "[ra3proj] frame %u %u %s at %.1f %.1f %.1f vel %.2f %.2f %.2f\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), prevPos.x, prevPos.y, prevPos.z, m_vel.x, m_vel.y, m_vel.z);

	if (!obj->isDisabledByType(DISABLED_HELD) || ra3TimedHeldMoves(obj))
	{
		Matrix3D mtx = *obj->getTransformMatrix();

		Bool ra3KeepXY = FALSE;
		const Real ra3KeepX = mtx.Get_X_Translation(), ra3KeepY = mtx.Get_Y_Translation();
		if (!ra3StopDriftOld())
		{
			const AIUpdateInterface *ai = obj->getAI();
			const RA3Mover *mover = ai != nullptr ? RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() : nullptr;
			if (mover != nullptr && RA3Mover::wingSpeedCarry(obj))
				mover = nullptr;
			if (mover != nullptr && mover->steppedBefore(TheGameLogic->getFrame()))
			{
				m_vel.x = 0.0f;
				m_vel.y = 0.0f;
				m_velMag = RA3_INVALID_VEL_MAG;
				ra3KeepXY = ra3StopKeepOn(obj);
			}
		}

		const Bool heightHeld = m_ra3HeightHeld;
		m_ra3HeightHeld = FALSE;
		const Real oldPosZ = integrateMotion(mtx);
		if (heightHeld)
		{
			mtx.Set_Z_Translation(oldPosZ);
			m_vel.z = 0.0f;
			m_velMag = RA3_INVALID_VEL_MAG;
		}
		if (ra3KeepXY)
		{
			mtx.Set_X_Translation(ra3KeepX);
			mtx.Set_Y_Translation(ra3KeepY);
			m_vel.x = 0.0f;
			m_vel.y = 0.0f;
			m_velMag = RA3_INVALID_VEL_MAG;
		}

		if (_isnan(mtx.Get_X_Translation()) || _isnan(mtx.Get_Y_Translation()) || _isnan(mtx.Get_Z_Translation()))
		{
			DEBUG_CRASH(("Object position is NAN, deleting."));
			TheGameLogic->destroyObject(obj);
		}

		if (getIsStunned())
		{
			if ((fabs(m_vel.x) < RA3_STUN_RELIEF_EPSILON &&
			     fabs(m_vel.y) < RA3_STUN_RELIEF_EPSILON &&
			     fabs(m_vel.z) < RA3_STUN_RELIEF_EPSILON) ||
			    obj->isSignificantlyAboveTerrain() == FALSE)
			{
				setStunned(false);
				if (!RA3ObjectExtension::knockLies(getObject()))
					getObject()->clearModelConditionState(MODELCONDITION_STUNNED);
			}
		}

		if (getFlag(HAS_PITCHROLLYAW))
		{
			Real yawRateToUse = m_yawRate * d->m_old.m_pitchRollYawFactor;
			Real pitchRateToUse = m_pitchRate * d->m_old.m_pitchRollYawFactor;
			Real rollRateToUse = m_rollRate * d->m_old.m_pitchRollYawFactor;
			Real offset = getCenterOfMassOffset();
			if (offset != 0.0f)
			{
				Vector3 xvec = mtx.Get_X_Vector();
				Real xy = sqrtf(sqr(xvec.X) + sqr(xvec.Y));
				Real pitchAngle = DETMATH_atan2(xvec.Z, xy);
				Real remainingAngle = (offset > 0) ? ((PI / 2) - pitchAngle) : (-(PI / 2) + pitchAngle);
				Real s = Sin(remainingAngle);
				pitchRateToUse *= s;
			}
			mtx.Rotate_X(rollRateToUse);
			mtx.Rotate_Y(pitchRateToUse);
			mtx.Rotate_Z(yawRateToUse);
		}

		ra3MoverPose(mtx, prevPos);

		const Real groundZ = floorHeight(obj, mtx.Get_X_Translation(), mtx.Get_Y_Translation(), oldPosZ);
		gotBounceForce = handleBounce(oldPosZ, mtx.Get_Z_Translation(), groundZ, &bounceForce);

		activeVelZ = m_vel.z;
		if (mtx.Get_Z_Translation() <= groundZ)
		{
			Real dz = groundZ - mtx.Get_Z_Translation();
			m_vel.z += dz;
			if (m_vel.z > 0.0f)
				m_vel.z = 0.0f;
			m_velMag = RA3_INVALID_VEL_MAG;
			mtx.Set_Z_Translation(groundZ);

			if (d->m_killWhenRestingOnGround && RA3Pathfinder::ra3Rules4Game() &&
			    !(CSE_LOGIC_ENV("CSE_RA3_FALLING_WRECK_WATER_OLD") && CSE_LOGIC_ENV("CSE_RA3_FALLING_WRECK_WATER_OLD")[0] == '1'))
			{
				Real seaZ = 0.0f;
				if (TheTerrainLogic->isUnderwater(mtx.Get_X_Translation(), mtx.Get_Y_Translation(), &seaZ) && groundZ >= seaZ - 0.1f)
				{
					m_vel.x = 0.0f;
					m_vel.y = 0.0f;
					m_vel.z = 0.0f;
					m_velMag = RA3_INVALID_VEL_MAG;
				}
			}

			setFlag(ALLOW_TO_FALL, false);

			if (getFlag(IS_STUNNED))
			{
				obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
				obj->setModelConditionState(MODELCONDITION_STUNNED);
			}
			else if (RA3ObjectExtension::standUpFrame(obj) && RA3ObjectExtension::knockLies(obj))
			{
				obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
				obj->setModelConditionState(MODELCONDITION_STUNNED);
			}
		}
		else if (mtx.Get_Z_Translation() > groundZ)
		{
			if (getFlag(IS_IN_FREEFALL))
			{
				obj->setDisabled(DISABLED_FREEFALL);
				obj->setModelConditionState(MODELCONDITION_FREEFALL);
			}
			else if (getFlag(STICK_TO_GROUND) && !getFlag(ALLOW_TO_FALL))
			{
				mtx.Set_Z_Translation(groundZ);
				if (d->m_killWhenRestingOnGround && RA3Pathfinder::ra3Rules4Game() &&
				    !(CSE_LOGIC_ENV("CSE_RA3_FALLING_WRECK_WATER_OLD") && CSE_LOGIC_ENV("CSE_RA3_FALLING_WRECK_WATER_OLD")[0] == '1'))
				{
					Real seaZ = 0.0f;
					if (TheTerrainLogic->isUnderwater(mtx.Get_X_Translation(), mtx.Get_Y_Translation(), &seaZ) && groundZ >= seaZ - 0.1f)
					{
						m_vel.x = 0.0f;
						m_vel.y = 0.0f;
						m_vel.z = 0.0f;
						m_velMag = RA3_INVALID_VEL_MAG;
					}
				}
			}
		}

		if (gotBounceForce)
		{
			Real yawAngle = getObject()->getTransformMatrix()->Get_Z_Rotation();
			setAngles(yawAngle, 0.0f, 0.0f);
			Matrix3D afterBounceMatrix = *getObject()->getTransformMatrix();
			afterBounceMatrix.Set_Translation(mtx.Get_Translation());
			obj->setTransformMatrix(&afterBounceMatrix);
		}
		else
		{
			obj->setTransformMatrix(&mtx);
		}
	}
	else if (RA3Pathfinder::ra3Rules4Game() &&
	         !(CSE_LOGIC_ENV("CSE_RA3_STASIS_VEL_SCRUB_OLD") && CSE_LOGIC_ENV("CSE_RA3_STASIS_VEL_SCRUB_OLD")[0] == '1') &&
	         !RA3Mover::wingSpeedCarry(obj))
	{
		m_vel.x = 0.0f;
		m_vel.y = 0.0f;
		m_velMag = RA3_INVALID_VEL_MAG;
	}

	m_accel.zero();
	m_previousOverlap = m_currentOverlap;
	m_currentOverlap = INVALID_ID;

	if (gotBounceForce && getFlag(ALLOW_BOUNCE))
		applyForce(&bounceForce);

	Bool airborneAtEnd = obj->isAboveTerrain();
	const Bool ra3Flyer = obj->isKindOf(KINDOF_AIRCRAFT);
	if (getFlag(WAS_AIRBORNE_LAST_FRAME) && !airborneAtEnd && !getFlag(IMMUNE_TO_FALLING_DAMAGE) && !ra3Flyer)
	{
		doBounceSound(prevPos);
		Coord3D normal;
		normal.x = normal.y = 0.0f;
		normal.z = -1.0f;
		obj->onCollide(nullptr, obj->getPosition(), &normal);

		Real netSpeed = -activeVelZ - d->m_old.m_minFallSpeedForDamage;
		const Bool ra3NoFallDamage = RA3Pathfinder::ra3Rules4Game() &&
			!(CSE_LOGIC_ENV("CSE_RA3_FALLDAMAGE_OLD") && CSE_LOGIC_ENV("CSE_RA3_FALLDAMAGE_OLD")[0] == '1');
		if (netSpeed > 0.0f && m_pui == nullptr && !ra3NoFallDamage)
		{
			const Real MIN_ANGLE_TAN = 3.0f;
			const Real TINY_DELTA = 0.01f;
			if ((fabs(m_vel.x) <= TINY_DELTA || fabs(activeVelZ / m_vel.x) >= MIN_ANGLE_TAN) &&
			    (fabs(m_vel.y) <= TINY_DELTA || fabs(activeVelZ / m_vel.y) >= MIN_ANGLE_TAN))
			{
				Real damageAmt = netSpeed * getMass() * d->m_old.m_fallHeightDamageFactor;
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = DAMAGE_FALLING;
				damageInfo.in.m_deathType = DEATH_SPLATTED;
				damageInfo.in.m_sourceID = obj->getID();
				damageInfo.in.m_amount = damageAmt;
				damageInfo.in.m_shockWaveAmount = 0.0f;
				obj->attemptDamage(&damageInfo);
				if (obj->isEffectivelyDead())
					obj->setModelConditionState(MODELCONDITION_SPLATTED);
			}
		}
	}

	if (!airborneAtEnd)
	{
		setFlag(IS_IN_FREEFALL, false);
		if (obj->isDisabledByType(DISABLED_FREEFALL))
			obj->clearDisabled(DISABLED_FREEFALL);
		obj->clearModelConditionState(MODELCONDITION_FREEFALL);
	}

	if (d->m_killWhenRestingOnGround && !airborneAtEnd && isRA3VerySmall3D(m_vel))
	{
		if (!obj->isKindOf(KINDOF_DRONE) || obj->isEffectivelyDead() || obj->isDisabledByType(DISABLED_UNMANNED))
			obj->kill();
	}

	setFlag(UPDATE_EVER_RUN, true);
	setFlag(WAS_AIRBORNE_LAST_FRAME, airborneAtEnd);
	setFlag(IS_IN_UPDATE, false);
	return calcSleepTime();
}

//-------------------------------------------------------------------------------------------------
/// (Command & Conquer 3 1.9: 655AD7-655AEF, 6054EE, E2) its AI's collision asks first whether either is a squad's member (what made it is a
/// HORDE) and does nothing then: a member never holds up its own squad, nor anyone else. Not done: its status word's bit 6 (+0x80)
static Bool cc3MemberCollides(const Object *obj, const Object *other)
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_MEMBER_COLLIDE_OLD");
	if (!Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return FALSE;
	return RA3HordeMemberUpdate::squadOf(obj) != nullptr || RA3HordeMemberUpdate::squadOf(other) != nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3OldCollide(Object *other, const Coord3D *loc, const Coord3D *normal)
{
	if (m_pui != nullptr)
	{
		if (m_pui->projectileHandleCollision(other))
			return;
	}

	Object *obj = getObject();
	Object *objContainedBy = obj->getContainedBy();

	if (other == nullptr)
	{
		if (objContainedBy)
			objContainedBy->onCollide(other, loc, normal);
		return;
	}

	Object *otherContainedBy = other->getContainedBy();
	if (otherContainedBy == obj || objContainedBy == other)
		return;

	if (obj->testStatus(OBJECT_STATUS_PARACHUTING) && other->testStatus(OBJECT_STATUS_PARACHUTING))
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai != nullptr && ai->getIgnoredObstacleID() == other->getID())
	{
		if (obj->isKindOf(KINDOF_INFANTRY) && other->isDisabledByType(DISABLED_UNMANNED))
		{
			RA3ObjectExtension::newPilot(other);
			other->clearDisabled(DISABLED_UNMANNED);
			other->setCaptured(true);
			other->defect(obj->getTeam(), 0);
			RA3Scripts::transferObjectName(obj->getName(), other);
			TheGameLogic->destroyObject(obj);
		}
		return;
	}

	AIUpdateInterface *aiOther = other->getAIUpdateInterface();
	if (aiOther != nullptr && aiOther->getIgnoredObstacleID() == obj->getID())
		return;

	if (isIgnoringCollisionsWith(other->getID()))
		return;

	Bool immobile = obj->isKindOf(KINDOF_IMMOBILE);
	Bool otherImmobile = other->isKindOf(KINDOF_IMMOBILE);

	if (immobile)
		return;

	if (!immobile && !otherImmobile && RA3Pathfinder::ra3Rules4Game() &&
	    !(CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD") && CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1'))
	{
		const Bool mySub = RA3WeaponStatuses::isOn(obj, "SUBMERGED") && !RA3WeaponStatuses::isOn(obj, "SURFACED");
		const Bool hisSub = RA3WeaponStatuses::isOn(other, "SUBMERGED") && !RA3WeaponStatuses::isOn(other, "SURFACED");
		if (mySub != hisSub)
			return;
	}

	if (RA3Pathfinder::ra3Rules4Game() &&
	    !(CSE_LOGIC_ENV("CSE_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD")[0] == '1'))
	{
		auto isAirMode = [](const Object *u) -> Bool
		{
			if (!u)
				return FALSE;
			if (u->isKindOf(KINDOF_AIRCRAFT))
				return TRUE;
			const AIUpdateInterface *uai = u->getAI();
			return uai != nullptr && (uai->getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0;
		};
		const Bool myAir = isAirMode(obj);
		const Bool hisAir = isAirMode(other);
		if (myAir != hisAir)
			return;
	}

	PhysicsBehavior *otherPhysics = other->getPhysics();
	if (otherPhysics)
	{
		if (otherPhysics->isIgnoringCollisionsWith(obj->getID()))
			return;
	}
	else if (!otherImmobile)
	{
		return;
	}

	if (checkForRA3OverlapCollision(other))
		return;

	if (ra3NewUpdate() && cc3MemberCollides(obj, other))
	{
		m_lastCollidee = other->getID();
		return;
	}

	if (ai != nullptr && RA3Push::active(obj) && RA3Push::onCollide(obj, other))
		return;

	// (C33E58, E2) no more: the original's physics takes no collisions, its AI's 7B78D0 is RA3Push::onCollide
	if (ra3NewUpdate())
	{
		m_lastCollidee = other->getID();
		return;
	}

	if (ai)
	{
		if (!((obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_PARACHUTING)) && otherImmobile))
		{
			Bool doForce = ai->processCollision(this, other);
			if (!doForce)
				return;
		}
	}

	pushApart(other, otherImmobile);
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::checkForRA3OverlapCollision(Object *other)
{
	const Bool ra3New = ra3NewUpdate();
	// (7A34E0 -> 6DDA50) only while its locomotor's speed is above 0.1
	if ((ra3New ? ra3CarrierSpeed(getObject()) <= 0.1f : isRA3VerySmall3D(*getVelocity())) && !RA3Crush::crushesStationary(getObject()))
		return false;
	// (6FD200) its place before this frame's step
	const Coord3D moved = ra3New ? ra3MovedNow() : *getVelocity();

	Object *crusherMe = getObject();
	Object *crusheeOther = other;

	Bool selfCrushingOther = RA3Crush::mayCrush(crusherMe, crusheeOther, crusherMe->canCrushOrSquish(crusheeOther, TEST_CRUSH_ONLY));
	Bool selfBeingCrushed = RA3Crush::mayCrush(crusheeOther, crusherMe, crusheeOther->canCrushOrSquish(crusherMe, TEST_CRUSH_ONLY));
	// CSE_RA3_CRUSH_STATUS_OLD=1: a grappler crushes nothing and a dragged one is crushed by nobody, as before
	const char *statusOld = CSE_LOGIC_ENV("CSE_RA3_CRUSH_STATUS_OLD");
	if (statusOld != nullptr && statusOld[0] == '1')
	{
		if (RA3WeaponStatuses::isOn(crusherMe, "GRAPPLE_UPDATE_ACTIVE") || RA3WeaponStatuses::isOn(crusheeOther, "IS_BEING_DRAGGED"))
			selfCrushingOther = FALSE;
		if (RA3WeaponStatuses::isOn(crusheeOther, "GRAPPLE_UPDATE_ACTIVE") || RA3WeaponStatuses::isOn(crusherMe, "IS_BEING_DRAGGED"))
			selfBeingCrushed = FALSE;
	}
	else if (RA3Pathfinder::ra3Rules4Game())
	{
		selfCrushingOther = selfCrushingOther && !RA3Crush::statusForbids(crusherMe, crusheeOther);
		selfBeingCrushed = selfBeingCrushed && !RA3Crush::statusForbids(crusheeOther, crusherMe);
	}

	if (selfCrushingOther && selfBeingCrushed)
		return false;
	if (selfBeingCrushed)
		return true;
	if (!selfCrushingOther)
		return false;

	ra3AddOverlap(crusheeOther);
	if (!ra3WasOverlapped(crusheeOther))
	{
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_CRUSH;
		damageInfo.in.m_deathType = DEATH_CRUSHED;
		damageInfo.in.m_sourceID = crusherMe->getID();
		damageInfo.in.m_amount = 0.0f;
		crusheeOther->attemptDamage(&damageInfo);
	}

	const Coord3D *crusheePos = crusheeOther->getPosition();
	const Coord3D *crusherPos = crusherMe->getPosition();

	BodyModuleInterface *crusheeBody = crusheeOther->getBodyModule();
	Bool frontCrushed = crusheeBody->getFrontCrushed();
	Bool backCrushed = crusheeBody->getBackCrushed();
	if (!(frontCrushed && backCrushed))
	{
		Bool crushIt = FALSE;
		const Coord3D *dir = crusherMe->getUnitDirectionVector2D();
		const Coord3D *crusheeDir = crusheeOther->getUnitDirectionVector2D();
		Real crushPointOffsetDistance = crusheeOther->getGeometryInfo().getMajorRadius() / 2;

		Coord3D crushPointOffset;
		crushPointOffset.x = crusheeDir->x * crushPointOffsetDistance;
		crushPointOffset.y = crusheeDir->y * crushPointOffsetDistance;
		crushPointOffset.z = 0;

		Coord3D comparisonCoord;
		Real dx, dy;

		CrushEnum crushTarget = NO_CRUSH;
		const Bool byDistance = RA3Crush::segmentByDistance();
		if (frontCrushed || backCrushed)
		{
			if (byDistance)
				crushTarget = TOTAL_CRUSH;
			else if (frontCrushed)
				crushTarget = BACK_END_CRUSH;
			else
				crushTarget = FRONT_END_CRUSH;
		}
		else if (byDistance)
		{
			const Real cx = crusheePos->x - crusherPos->x, cy = crusheePos->y - crusherPos->y;
			const Real center2 = cx * cx + cy * cy;
			const Real fx = cx + crushPointOffset.x, fy = cy + crushPointOffset.y;
			const Real front2 = fx * fx + fy * fy;
			const Real bx = cx - crushPointOffset.x, by = cy - crushPointOffset.y;
			const Real back2 = bx * bx + by * by;
			if (center2 <= front2 && center2 <= back2)
				crushTarget = TOTAL_CRUSH;
			else if (back2 <= front2)
				crushTarget = BACK_END_CRUSH;
			else
				crushTarget = FRONT_END_CRUSH;
		}
		else
		{
			Real frontPerpLength, backPerpLength, centerPerpLength;
			Coord3D frontVector, backVector, centerVector;
			{
				comparisonCoord = *crusheePos;
				comparisonCoord.x += crushPointOffset.x;
				comparisonCoord.y += crushPointOffset.y;
				frontVector = comparisonCoord;
				frontVector.x -= crusherPos->x;
				frontVector.y -= crusherPos->y;
				frontVector.z = 0;
				Real rayLength = frontVector.x * dir->x + frontVector.y * dir->y;
				Coord3D dirVector = { rayLength * dir->x, rayLength * dir->y, 0 };
				Coord3D perpVector = { dirVector.x - frontVector.x, dirVector.y - frontVector.y, 0 };
				frontPerpLength = perpVector.length();
			}
			{
				comparisonCoord = *crusheePos;
				comparisonCoord.x -= crushPointOffset.x;
				comparisonCoord.y -= crushPointOffset.y;
				backVector = comparisonCoord;
				backVector.x -= crusherPos->x;
				backVector.y -= crusherPos->y;
				backVector.z = 0;
				Real rayLength = backVector.x * dir->x + backVector.y * dir->y;
				Coord3D dirVector = { rayLength * dir->x, rayLength * dir->y, 0 };
				Coord3D perpVector = { dirVector.x - backVector.x, dirVector.y - backVector.y, 0 };
				backPerpLength = perpVector.length();
			}
			{
				comparisonCoord = *crusheePos;
				centerVector = comparisonCoord;
				centerVector.x -= crusherPos->x;
				centerVector.y -= crusherPos->y;
				centerVector.z = 0;
				Real rayLength = centerVector.x * dir->x + centerVector.y * dir->y;
				Coord3D dirVector = { rayLength * dir->x, rayLength * dir->y, 0 };
				Coord3D perpVector = { dirVector.x - centerVector.x, dirVector.y - centerVector.y, 0 };
				centerPerpLength = perpVector.length();
			}

			if ((frontPerpLength <= centerPerpLength) && (frontPerpLength <= backPerpLength))
			{
				if (ra3PerpsLogicallyEqual(frontPerpLength, centerPerpLength))
					crushTarget = (frontVector.length() < centerVector.length()) ? FRONT_END_CRUSH : TOTAL_CRUSH;
				else if (ra3PerpsLogicallyEqual(frontPerpLength, backPerpLength))
					crushTarget = (frontVector.length() < backVector.length()) ? FRONT_END_CRUSH : BACK_END_CRUSH;
				else
					crushTarget = FRONT_END_CRUSH;
			}
			else if ((backPerpLength <= centerPerpLength) && (backPerpLength <= frontPerpLength))
			{
				if (ra3PerpsLogicallyEqual(backPerpLength, centerPerpLength))
					crushTarget = (backVector.length() < centerVector.length()) ? BACK_END_CRUSH : TOTAL_CRUSH;
				else if (ra3PerpsLogicallyEqual(backPerpLength, frontPerpLength))
					crushTarget = (backVector.length() < frontVector.length()) ? BACK_END_CRUSH : FRONT_END_CRUSH;
				else
					crushTarget = BACK_END_CRUSH;
			}
			else
			{
				if (ra3PerpsLogicallyEqual(centerPerpLength, frontPerpLength))
					crushTarget = (centerVector.length() < frontVector.length()) ? TOTAL_CRUSH : FRONT_END_CRUSH;
				else if (ra3PerpsLogicallyEqual(centerPerpLength, backPerpLength))
					crushTarget = (centerVector.length() < backVector.length()) ? TOTAL_CRUSH : BACK_END_CRUSH;
				else
					crushTarget = TOTAL_CRUSH;
			}
		}

		Real distanceTooFarSquared = 2.25f * crushPointOffsetDistance * crushPointOffsetDistance;
		if (crushTarget == TOTAL_CRUSH)
			comparisonCoord = *crusheePos;
		else if (crushTarget == FRONT_END_CRUSH)
			comparisonCoord = { crusheePos->x + crushPointOffset.x, crusheePos->y + crushPointOffset.y, crusheePos->z };
		else if (crushTarget == BACK_END_CRUSH)
			comparisonCoord = { crusheePos->x - crushPointOffset.x, crusheePos->y - crushPointOffset.y, crusheePos->z };

		if (crushTarget != NO_CRUSH)
		{
			dx = comparisonCoord.x - crusherPos->x;
			dy = comparisonCoord.y - crusherPos->y;
			Real dot = dir->x * dx + dir->y * dy;
			Real distanceSquared = (dx * dx) + (dy * dy);
			if (RA3Crush::pointPassed(dot, distanceSquared, distanceTooFarSquared, *dir, comparisonCoord, *crusherPos, moved))
				crushIt = TRUE;
		}

		if (RA3Crush::crushesOnContact(crusherMe, crusheeOther))
			crushIt = RA3Crush::directionPasses(crusherMe, crusheeOther, moved, getForwardSpeed2D() < 0.0f);

		if (RA3Crush::vehicleStyleCrush(crusherMe, crusheeOther))
		{
			RA3PhysicsBehavior *victimPhysics = RA3PhysicsBehavior::of(crusheeOther);
			if (victimPhysics != nullptr
				&& RA3Crush::directionPasses(crusherMe, crusheeOther, moved, getForwardSpeed2D() < 0.0f)
				&& victimPhysics->ra3StartVehicleCrush(crusherMe))
			{
				RA3Crush::applyDeceleration(crusherMe, crusheeOther);
				AudioEventRTS crushing = *crusherMe->getTemplate()->getPerUnitSound("SoundCrushing");
				crushing.setObjectID(crusherMe->getID());
				TheAudio->addAudioEvent(&crushing);
			}
			else if (crusheeOther->getPhysics() == nullptr
				&& RA3Crush::startPending(crusherMe, crusheeOther, moved, getForwardSpeed2D() < 0.0f))
			{
				RA3Crush::applyDeceleration(crusherMe, crusheeOther);
				AudioEventRTS crushing = *crusherMe->getTemplate()->getPerUnitSound("SoundCrushing");
				crushing.setObjectID(crusherMe->getID());
				TheAudio->addAudioEvent(&crushing);
			}
			crushIt = FALSE;
		}

		if (crushIt && !RA3Crush::fastEnough(crusherMe))
			crushIt = FALSE;

		if (crushIt)
		{
			RA3Crush::applyDeceleration(crusherMe, crusheeOther);
			if (!crusheeOther->isEffectivelyDead())
			{
				AudioEventRTS crushing = *crusherMe->getTemplate()->getPerUnitSound("SoundCrushing");
				crushing.setObjectID(crusherMe->getID());
				TheAudio->addAudioEvent(&crushing);
			}
			if (!RA3Crush::kill(crusherMe, crusherMe->getID(), crusheeOther, TRUE))
			{
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = DAMAGE_CRUSH;
				damageInfo.in.m_deathType = DEATH_CRUSHED;
				damageInfo.in.m_sourceID = crusherMe->getID();
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				crusheeOther->attemptDamage(&damageInfo);
			}
		}
	}

	return true;
}
