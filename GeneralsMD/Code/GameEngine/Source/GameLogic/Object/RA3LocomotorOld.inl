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

// RA3LocomotorOld.inl -- RA3Locomotor's ways that only a switch at 1 or Command & Conquer 3's games reach. Included by RA3Locomotor.cpp

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getMaxTurnRate( BodyDamageType condition ) const
{
	Real turn = IS_CONDITION_BETTER( condition, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState )
		? m_template->m_maxTurnRate
		: m_template->m_maxTurnRateDamaged;

	if (turn > m_maxTurnRate)
		turn = m_maxTurnRate;

	if (getFlag( ULTRA_ACCURATE ))
		turn *= 2.0f;

	return turn;
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::getMaxAcceleration( BodyDamageType condition ) const
{
	Real accel = IS_CONDITION_BETTER( condition, (BodyDamageType)SageUnitAISettings::get().m_movementPenaltyDamageState )
		? m_baseAcceleration
		: m_baseAccelerationDamaged;

	if (accel > m_maxAccel)
		accel = m_maxAccel;

	return accel;
}

//-------------------------------------------------------------------------------------------------
PhysicsTurningType RA3Locomotor::ra3OldRotateTowards( Object *obj, const Coord3D &goalPos, Real *relAngle )
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real turnRate = getMaxTurnRate( bdt );
	if (m_ra3WingsMove && obj->getPhysics())
	{
		const Coord3D *vel = obj->getPhysics()->getVelocity();
		const Real speed = sqrtf( vel->x * vel->x + vel->y * vel->y );
		const Real radius = ra3WingsTurnRadius( obj, speed );
		if (radius > 0.0f && speed / radius < turnRate)
			turnRate = speed / radius;
		static const Int wingsLog = getenv("GGC_RA3_WINGS_LOG") ? atoi( getenv("GGC_RA3_WINGS_LOG") ) : 0;
		if (wingsLog && (wingsLog == 1 || wingsLog == (Int)obj->getID()))
			fprintf( stderr, "[ra3wings] frame %u id %u %s at %.1f %.1f facing %.4f speed %.1f radius %.1f rate %.1f deg/s (TurnRate %.1f)\n",
				TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
				obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation(),
				speed * LOGICFRAMES_PER_SECOND, radius, turnRate * LOGICFRAMES_PER_SECOND * 180.0f / PI,
				getMaxTurnRate( bdt ) * LOGICFRAMES_PER_SECOND * 180.0f / PI );
	}
	return rotateObjAroundLocoPivot( obj, goalPos, turnRate, relAngle );
}

//-------------------------------------------------------------------------------------------------
PhysicsTurningType RA3Locomotor::rotateObjAroundLocoPivot( Object *obj, const Coord3D &goalPos,
                                                           Real maxTurnRate, Real *relAngle )
{
	const Real angle = obj->getOrientation();
	Real offset = getTurnPivotOffset();
	PhysicsTurningType turn = TURN_NONE;

	if (getFlag( IS_BRAKING ))
		offset = 0.0f;
	if (offset != 0.0f)
	{
		const Real radius = obj->getGeometryInfo().getBoundingCircleRadius();
		const Real turnPointOffset = offset * radius;
		Coord3D turnPos = *obj->getPosition();
		const Coord3D *dir = obj->getUnitDirectionVector2D();
		turnPos.x += dir->x * turnPointOffset;
		turnPos.y += dir->y * turnPointOffset;
		const Real dx = goalPos.x - turnPos.x;
		const Real dy = goalPos.y - turnPos.y;
		if (fabs( dx ) < 0.1f && fabs( dy ) < 0.1f)
			return TURN_NONE;
		const Real desiredAngle = DETMATH_atan2( dy, dx );
		Real amount = stdAngleDiff( desiredAngle, angle );
		if (relAngle)
			*relAngle = amount;
		if (amount > maxTurnRate)
		{
			amount = maxTurnRate;
			turn = TURN_POSITIVE;
		}
		else if (amount < -maxTurnRate)
		{
			amount = -maxTurnRate;
			turn = TURN_NEGATIVE;
		}
		else
		{
			turn = TURN_NONE;
		}
		Matrix3D mtx;
		Matrix3D tmp( 1 );
		tmp.Translate( turnPos.x, turnPos.y, 0.0f );
		tmp.In_Place_Pre_Rotate_Z( amount );
		tmp.Translate( -turnPos.x, -turnPos.y, 0.0f );
		mtx.mul( tmp, *obj->getTransformMatrix() );
		obj->setTransformMatrix( &mtx );
	}
	else
	{
		const Real desiredAngle = DETMATH_atan2( goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x );
		Real amount = stdAngleDiff( desiredAngle, angle );
		if (relAngle)
			*relAngle = amount;
		if (amount > maxTurnRate)
		{
			amount = maxTurnRate;
			turn = TURN_POSITIVE;
		}
		else if (amount < -maxTurnRate)
		{
			amount = -maxTurnRate;
			turn = TURN_NEGATIVE;
		}
		else
		{
			turn = TURN_NONE;
		}
		obj->setOrientation( normalizeAngle( angle + amount ) );
	}
	return turn;
}

//-------------------------------------------------------------------------------------------------
void RA3Locomotor::ra3OldNewPath( Object *obj, Path *path )
{
	if (obj && ra3WingsRadiusOn( this ))
	{
		const Real speed = obj->getPhysics() ? obj->getPhysics()->getForwardSpeed2D() : 0.0f;
		const Real top = getMaxSpeedForCondition( obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE );
		Real base = speed > 0.25f * top ? m_template->m_ra3FastTurnRadius : m_template->m_ra3SlowTurnRadius;
		if (ra3LocoXsdOn( obj ))
		{
			Real sizeScale = 1.0f;
			if (const SageAttributeModifierPool *pool = RA3ObjectExtension::attributeModifierPool(obj))
				pool->fold( SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, sizeScale );
			base *= sizeScale;
		}
		const Real scale = GameLogicRandomValueReal( m_template->m_ra3MinRandomTurnRadiusScale, m_template->m_ra3MaxRandomTurnRadiusScale );
		m_ra3WingsRadius = base * scale;
		static const Int wingsLog = getenv("GGC_RA3_WINGS_LOG") ? atoi( getenv("GGC_RA3_WINGS_LOG") ) : 0;
		if (wingsLog && (wingsLog == 1 || wingsLog == (Int)obj->getID()))
			fprintf( stderr, "[ra3wings] frame %u id %u %s new path: speed %.1f of %.1f, %s radius %.1f, scale %.3f (%.2f-%.2f)\n",
				TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
				speed * LOGICFRAMES_PER_SECOND, top * LOGICFRAMES_PER_SECOND,
				speed > 0.25f * top ? "fast" : "slow", m_ra3WingsRadius, scale,
				m_template->m_ra3MinRandomTurnRadiusScale, m_template->m_ra3MaxRandomTurnRadiusScale );
	}
	if (RA3Mover::handles( obj, this ))
	{
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			ai->ra3MoverNewPath( path );
		return;
	}
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD") && GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD")[0] == '1';
	if (old || !m_template->m_ra3ReorientAtStart || !path || !obj || !obj->getPhysics() || !path->getFirstNode())
		return;
	PhysicsBehavior *physics = obj->getPhysics();
	const Real speed = physics->getForwardSpeed2D();
	if (speed <= 0.0f)
		return;
	const Real top = getMaxSpeedForCondition( obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE );
	if (speed > 0.25f * top && m_template->m_ra3FastTurnRadius > 0.0f)
		return;
	PathNode *first = path->getFirstNode();
	const PathNode *next = first->getNextOptimized();
	if (!next)
		return;
	const Real dx = next->getPosition()->x - obj->getPosition()->x;
	const Real dy = next->getPosition()->y - obj->getPosition()->y;
	if (dx * dx + dy * dy < 0.01f)
		return;
	const Real off = stdAngleDiff( DETMATH_atan2( dy, dx ), obj->getOrientation() );
	if (fabs( off ) > PI / 4.0f)
		physics->scrubVelocity2D( 0.0f );
}

//-------------------------------------------------------------------------------------------------
Real RA3Locomotor::ra3EffectivePreferredHeight( const Object *obj, const Coord3D &pos, Real surfaceHt, Bool *outUsedLookAhead )
{
	if (outUsedLookAhead != nullptr)
		*outUsedLookAhead = FALSE;
	if (obj == nullptr || !ra3LocoXsdOn( obj ))
		return m_preferredHeight;
	const AIUpdateInterface *ai = obj->getAI();
	const Real prefH = m_preferredHeight;
	const Real atkH = m_template->m_ra3PreferredAttackHeight;
	const Real climbDist = m_template->m_ra3AttackPathClimbDistance;
	const Real diveStart = m_template->m_ra3AttackPathDiveDistanceStart;
	const Real diveEnd = m_template->m_ra3AttackPathDiveDistanceEnd;
	if (atkH > 0.0f && ai != nullptr)
	{
		const Object *victim = ai->getCurrentVictim();
		const Coord3D *goal = victim != nullptr ? victim->getPosition() : (ai->isAttacking() ? ai->getGoalPosition() : nullptr);
		const Bool attacking = victim != nullptr || ai->isAttacking();
		const Real radius = fabs( m_template->m_ra3CirclingRadius > 0.0f ? m_template->m_ra3CirclingRadius : m_template->m_circlingRadius );
		Real dist2D = 1.0e9f;
		if (goal != nullptr)
		{
			const Real dx = goal->x - pos.x, dy = goal->y - pos.y;
			dist2D = sqrtf( dx * dx + dy * dy );
		}
		if (climbDist > 0.0f || diveStart > 0.0f)
		{
			if (m_ra3AttackHeightState == 0 && attacking && !getFlag( MAINTAIN_POS_IS_VALID ))
				m_ra3AttackHeightState = diveStart > 0.0f && dist2D <= diveStart ? 5 : 4;
			if (m_ra3AttackHeightState == 4)
			{
				if (!attacking)
					m_ra3AttackHeightState = 0;
				else if (diveStart > 0.0f && dist2D <= diveStart)
					m_ra3AttackHeightState = 5;
				else if (climbDist > 0.0f)
				{
					Real t = dist2D / climbDist;
					if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
					return atkH + (prefH - atkH) * t;
				}
			}
			if (m_ra3AttackHeightState == 5)
			{
				if (!attacking || dist2D <= diveEnd)
					m_ra3AttackHeightState = 0;
				else if (diveStart > diveEnd)
				{
					Real t = (dist2D - diveEnd) / (diveStart - diveEnd);
					if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
					return atkH + (prefH - atkH) * (1.0f - t);
				}
			}
		}
		else if (radius > 0.0f)
		{
			switch (m_ra3AttackHeightState)
			{
			case 0:
				if (!getFlag( MAINTAIN_POS_IS_VALID ) && attacking && dist2D < radius)
					m_ra3AttackHeightState = 1;
				break;
			case 1:
				if (!attacking)
					m_ra3AttackHeightState = 2;
				else
				{
					Real t = dist2D / radius;
					if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
					return atkH + (prefH - atkH) * t;
				}
				break;
			case 2:
				{
					Real t = (dist2D / radius) * 2.0f;
					if (t >= 1.0f || !attacking)
					{
						m_ra3AttackHeightState = 0;
						return prefH;
					}
					if (t < 0.0f) t = 0.0f;
					return atkH + (prefH - atkH) * t;
				}
			default:
				m_ra3AttackHeightState = 0;
				break;
			}
		}
	}
	else
	{
		m_ra3AttackHeightState = 0;
	}

	if ((m_template->m_surfaces & LOCOMOTORSURFACE_AIR) != 0 && m_template->m_ra3LookAheadMult > 0.0f &&
		!obj->isEffectivelyDead() && !parkedOrLanding( obj, ai != nullptr && ai->isAttacking() ))
	{
		const PhysicsBehavior *physics = obj->getPhysics();
		Real curSpeed = physics != nullptr ? fabs( physics->getForwardSpeed2D() ) : 0.0f;
		if (RA3Mover::handles( obj, this ) && RA3AIUpdateInterface::fromAI( ai ) != nullptr && RA3AIUpdateInterface::fromAI( ai )->getRA3Mover() != nullptr)
			curSpeed = RA3AIUpdateInterface::fromAI( ai )->getRA3Mover()->getLoco().speed;
		const Real lookDist = m_template->m_ra3LookAheadMult * 15.0f * curSpeed;
		if (lookDist > 1.0f)
		{
			Region3D ext;
			TheTerrainLogic->getExtent( &ext );
			const Coord3D *dir = obj->getUnitDirectionVector2D();
			const Real ax = pos.x + dir->x * lookDist, ay = pos.y + dir->y * lookDist;
			const Real mx = pos.x + dir->x * (lookDist * 0.5f), my = pos.y + dir->y * (lookDist * 0.5f);
			Real aheadHt = surfaceHt;
			if (ax > ext.lo.x && ax < ext.hi.x && ay > ext.lo.y && ay < ext.hi.y)
				aheadHt = max( aheadHt, getSurfaceHtAtPt( ax, ay, pos.z ) );
			if (mx > ext.lo.x && mx < ext.hi.x && my > ext.lo.y && my < ext.hi.y)
				aheadHt = max( aheadHt, getSurfaceHtAtPt( mx, my, pos.z ) );
			const Real rise = aheadHt - surfaceHt;
			const Real tolSpeed = m_template->m_ra3TakeOffAndLandingSpeed > 0.0f ? m_template->m_ra3TakeOffAndLandingSpeed : m_template->m_takeOffAndLandingSpeed;
			if (rise > 0.0f && rise > tolSpeed)
			{
				Real slowFrames = ceilf( m_template->m_ra3TakeOffAndLandingSlowDownTime * 15.0f );
				if (slowFrames < 1.0f)
					slowFrames = 1.0f;
				if (outUsedLookAhead != nullptr)
					*outUsedLookAhead = TRUE;
				return prefH + rise / slowFrames;
			}
		}
	}
	return prefH;
}
