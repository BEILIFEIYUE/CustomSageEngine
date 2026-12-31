// RA3WeaponTemplateOld.inl -- what RA3WeaponTemplate.cpp did before, for its switches alone.

namespace
{
/// where the segment a -> b first goes into the shape (t in 0..1) and the face's outward normal; FALSE when it does not
/// go in (or starts inside)
Bool ra3CpEnter( const RA3CpShape &s, const Coord3D &a, const Coord3D &b, Real &tHit, Coord3D &n )
{
	if ( ra3CpInside( s, a ) )
		return FALSE;
	const Real dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
	n.zero();
	if ( s.type == GEOMETRY_BOX )
	{
		const Real lo[3] = { s.x - s.major, s.y - s.minor, s.z }, hi[3] = { s.x + s.major, s.y + s.minor, s.z + s.height };
		const Real o[3] = { a.x, a.y, a.z }, d[3] = { dx, dy, dz };
		Real tEnter = 0.0f, tExit = 1.0f, sign = 0.0f;
		Int axis = -1;
		for ( Int k = 0; k < 3; ++k )
		{
			if ( fabs( d[k] ) < 1.0e-6f )
			{
				if ( o[k] < lo[k] || o[k] > hi[k] )
					return FALSE;
				continue;
			}
			Real t0 = ( lo[k] - o[k] ) / d[k], t1 = ( hi[k] - o[k] ) / d[k], sg = -1.0f;
			if ( t0 > t1 )
			{
				const Real tmp = t0;
				t0 = t1;
				t1 = tmp;
				sg = 1.0f;
			}
			if ( t0 > tEnter )
			{
				tEnter = t0;
				axis = k;
				sign = sg;
			}
			if ( t1 < tExit )
				tExit = t1;
			if ( tEnter > tExit )
				return FALSE;
		}
		if ( axis < 0 )
			return FALSE;
		tHit = tEnter;
		if ( axis == 0 ) n.x = sign; else if ( axis == 1 ) n.y = sign; else n.z = sign;
		return TRUE;
	}
	const Real ox = a.x - s.x, oy = a.y - s.y;
	if ( s.type == GEOMETRY_SPHERE )
	{
		const Real oz = a.z - s.z;
		const Real qa = dx * dx + dy * dy + dz * dz, qb = 2.0f * ( ox * dx + oy * dy + oz * dz );
		const Real qc = ox * ox + oy * oy + oz * oz - s.major * s.major, disc = qb * qb - 4.0f * qa * qc;
		if ( qa < 1.0e-9f || disc < 0.0f )
			return FALSE;
		const Real t = ( -qb - sqrtf( disc ) ) / ( 2.0f * qa );
		if ( t < 0.0f || t > 1.0f || s.major <= 0.0f )
			return FALSE;
		tHit = t;
		n.x = ( ox + t * dx ) / s.major;
		n.y = ( oy + t * dy ) / s.major;
		n.z = ( oz + t * dz ) / s.major;
		return TRUE;
	}
	// a cylinder: its side, then its two ends
	Real best = 2.0f;
	const Real qa = dx * dx + dy * dy;
	if ( qa > 1.0e-9f && s.major > 0.0f )
	{
		const Real qb = 2.0f * ( ox * dx + oy * dy ), qc = ox * ox + oy * oy - s.major * s.major, disc = qb * qb - 4.0f * qa * qc;
		if ( disc >= 0.0f )
		{
			const Real t = ( -qb - sqrtf( disc ) ) / ( 2.0f * qa );
			const Real z = a.z + t * dz;
			if ( t >= 0.0f && t <= 1.0f && z >= s.z && z <= s.z + s.height )
			{
				best = t;
				n.x = ( ox + t * dx ) / s.major;
				n.y = ( oy + t * dy ) / s.major;
				n.z = 0.0f;
			}
		}
	}
	if ( fabs( dz ) > 1.0e-6f )
	{
		const Real zc = dz > 0.0f ? s.z : s.z + s.height;
		const Real t = ( zc - a.z ) / dz;
		const Real px = ox + t * dx, py = oy + t * dy;
		if ( t >= 0.0f && t <= 1.0f && t < best && px * px + py * py <= s.major * s.major )
		{
			best = t;
			n.x = 0.0f;
			n.y = 0.0f;
			n.z = dz > 0.0f ? -1.0f : 1.0f;
		}
	}
	if ( best > 1.0f )
		return FALSE;
	tHit = best;
	return TRUE;
}

/// the ray from a to p against all the shapes: the nearest face hit -> p = 1 inside it; FALSE when none
Bool ra3CpRay( const std::vector<RA3CpShape> &shapes, const Coord3D &a, Coord3D &p )
{
	Real best = 2.0f;
	Coord3D bn;
	bn.zero();
	for ( size_t i = 0; i < shapes.size(); ++i )
	{
		Real t;
		Coord3D n;
		if ( ra3CpEnter( shapes[i], a, p, t, n ) && t < best )
		{
			best = t;
			bn = n;
		}
	}
	if ( best > 1.0f )
		return FALSE;
	Coord3D hit;
	hit.x = a.x + best * ( p.x - a.x ) - bn.x;
	hit.y = a.y + best * ( p.y - a.y ) - bn.y;
	hit.z = a.z + best * ( p.z - a.z ) - bn.z;
	p = hit;
	return TRUE;
}
}

/// CSE_RA3_CONTACT_POINTS_OLD=1, and Uprising's
static Bool ra3PickContactPointOld( const Object *victim, const Coord3D *from, const RA3WeaponTemplate *weapon, Coord3D &local, Bool &fixed )
{
	const std::vector<Coord3D> &points = RA3GeometryInfo::of(victim->getTemplate()).getContactPoints();
	fixed = victim->isKindOf( KINDOF_STRUCTURE ) || victim->isKindOf( KINDOF_IMMOBILE );
	// CustomSageEngine (rules 4, E275 12-18, TARGET_BONE: WC16-2, 747810 -> 725D90, E1 + E2) when target is a structure or immobile and the
	// weapon specifies PreferredTargetBone (AlliedBaseDefenseAdvancedPrismLink = FX_WeaponA), look up the public bone first; if found,
	// use it directly and skip the 0..12345678 random draw. CSE_RA3_TARGET_BONE_OLD=1: draw as before
	if ( fixed && weapon != nullptr && weapon->getRA3PreferredTargetBone().isNotEmpty() && RA3WeaponTemplate::ra3TargetBoneOn() )
	{
		Coord3D boneWorld;
		if ( victim->getSingleLogicalBonePosition( weapon->getRA3PreferredTargetBone().str(), &boneWorld, nullptr ) )
		{
			ra3CpToLocal( victim, boneWorld, local );
			return TRUE;
		}
	}
	const char *reacquireGeomOld = CSE_LOGIC_ENV("CSE_RA3_REACQUIRE_GEOM_CP_OLD");
	const Bool allowVehicleGeom = !(reacquireGeomOld != nullptr && reacquireGeomOld[0] == '1') && victim->isKindOf( KINDOF_VEHICLE );
	if ( !fixed && points.empty() && !allowVehicleGeom )
		return FALSE;
	std::vector<RA3CpShape> shapes;
	ra3CpShapes( victim, shapes );
	if ( points.empty() && shapes.empty() )
		return FALSE;
	const Int n = (Int)points.size();
	const Int r = GameLogicRandomValue( 0, 12345678 );
	Coord3D p;
	p.zero();
	if ( n == 1 )
		p = points[0];
	else if ( n >= 2 )
	{
		const Int i = r % ( n - 1 );
		const Real t = (Real)( ( r >> 8 ) & 255 ) / 255.0f;
		p.x = t * points[i].x + ( 1.0f - t ) * points[i + 1].x;
		p.y = t * points[i].y + ( 1.0f - t ) * points[i + 1].y;
		p.z = t * points[i].z + ( 1.0f - t ) * points[i + 1].z;
	}
	else if ( allowVehicleGeom && !shapes.empty() )
	{
		// Retail 0x00747810 -> 0x00717190: ContactPointGeneration="VEHICLE" generates spread points within geometry volume
		const RA3CpShape &sh = shapes[(size_t)(r % (Int)shapes.size())];
		const Real ux = ( (Real)( ( r >> 3 ) & 255 ) / 127.5f ) - 1.0f;
		const Real uy = ( (Real)( ( r >> 11 ) & 255 ) / 127.5f ) - 1.0f;
		const Real uz = 0.25f + 0.60f * ( (Real)( ( r >> 17 ) & 63 ) / 63.0f );
		const Real rx = sh.major > 0.0f ? sh.major * 0.6f : 5.0f;
		const Real ry = ( sh.type == GEOMETRY_BOX && sh.minor > 0.0f ) ? sh.minor * 0.6f : rx;
		p.x = sh.x + ux * rx;
		p.y = sh.y + uy * ry;
		p.z = sh.z + uz * ( sh.height > 0.0f ? sh.height : rx );
	}
	Real top = 0.0f;
	for ( size_t i = 0; i < shapes.size(); ++i )
		if ( ra3CpTop( shapes[i] ) > top )
			top = ra3CpTop( shapes[i] );
	if ( p.z < 0.1f * top )
		p.z = 0.1f * top;
	if ( p.z > top )
		p.z = top;
	Bool inside = FALSE;
	for ( size_t i = 0; i < shapes.size() && !inside; ++i )
		inside = ra3CpInside( shapes[i], p );
	if ( !inside && !shapes.empty() )
		ra3CpCentre( shapes[0], 0.5f, p );
	if ( from != nullptr && !shapes.empty() && !( victim->isKindOf( KINDOF_INFANTRY ) && n == 1 ) )
	{
		Coord3D a;
		ra3CpToLocal( victim, *from, a );
		if ( !ra3CpRay( shapes, a, p ) )
		{
			Coord3D q;
			ra3CpCentre( shapes[GameLogicRandomValue( 0, (Int)shapes.size() - 1 )], 1.0f / 3.0f, q );
			if ( ra3CpRay( shapes, a, q ) )
				p = q;
			else
				p.zero();
		}
	}
	local = p;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Zero Hour's standard damage: what a weapon did that has no nugget, or none that we can do. 1.12 has nothing like it (75A5D0 and 7B0420 -> 79F930
	do a weapon's nuggets and no more, E1). Only for Command & Conquer 3 and Kane's Wrath, a Generals game with these units beside, and
	CSE_RA3_NO_NUGGET_OLD=1 / CSE_RA3_STANDARD_DAMAGE_OLD=1 */
void RA3WeaponTemplate::standardDamageOld(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation) const
{
	Object *source = TheGameLogic->findObjectByID(sourceID);	// might be null...

//DEBUG_LOG(("WeaponTemplate::dealDamageInternal: dealing damage %s at frame %d",m_name.str(),TheGameLogic->getFrame()));

	// if there's a specific victim, use it's pos (overriding the value passed in)
	Object *primaryVictim = victimID ? TheGameLogic->findObjectByID(victimID) : nullptr;	// might be null...
	if (primaryVictim)
	{
		pos = primaryVictim->getPosition();
	}

	DamageType damageType = getDamageType();
	DeathType deathType = getDeathType();
	ObjectStatusTypes damageStatusType = getDamageStatusType();
	if (getProjectileTemplate() == nullptr || isProjectileDetonation)
	{
		SimpleObjectIterator *iter;
		Object *curVictim;
		Real curVictimDistSqr;

		Real primaryRadius = getPrimaryDamageRadius(bonus);
		Real secondaryRadius = getSecondaryDamageRadius(bonus);
		Real primaryDamage = getPrimaryDamage(bonus);
		Real secondaryDamage = getSecondaryDamage(bonus);
		Int affects = getAffectsMask();

		DEBUG_ASSERTCRASH(secondaryRadius >= primaryRadius || secondaryRadius == 0.0f, ("secondary radius should be >= primary radius (or zero)"));

		Real primaryRadiusSqr = sqr(primaryRadius);
		Real radius = max(primaryRadius, secondaryRadius);
		if (radius > 0.0f)
		{
			iter = ThePartitionManager->iterateObjectsInRange(pos, radius, DAMAGE_RANGE_CALC_TYPE);
			curVictim = iter->firstWithNumeric(&curVictimDistSqr);
		}
		else
		{
			//DEBUG_ASSERTCRASH(primaryVictim != nullptr, ("weapons without radii should always pass in specific victims"));
			// check against victimID rather than primaryVictim, since we may have targeted a legitimate victim
			// that got killed before the damage was dealt... (srj)
			//DEBUG_ASSERTCRASH(victimID != 0, ("weapons without radii should always pass in specific victims"));
			iter = nullptr;
			curVictim = primaryVictim;
			curVictimDistSqr = 0.0f;

			if( affects & WEAPON_KILLS_SELF )
			{
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = damageType;
				damageInfo.in.m_deathType = deathType;
				damageInfo.in.m_sourceID = sourceID;
				damageInfo.in.m_sourcePlayerMask = 0;
				damageInfo.in.m_damageStatusType = damageStatusType;
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				source->attemptDamage( &damageInfo );
				return;
			}
		}
		MemoryPoolObjectHolder hold(iter);

		for (; curVictim != nullptr; curVictim = iter ? iter->nextWithNumeric(&curVictimDistSqr) : nullptr)
		{
			const char *riftColOld = CSE_LOGIC_ENV("CSE_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
			if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(curVictim, "NOT_IN_WORLD"))
				continue;
			Bool killSelf = false;
			// CustomSageEngine (Red Alert 3, bridges, commit 4b; test15's C2): a Red Alert 3 bridge's part is hurt only as the shot's
			// target, not by another's blast (RA3BridgeBuilderBehavior::splashSpares; Generals: never)
			if (RA3BridgeBuilderBehavior::splashSpares(curVictim, victimID, INVALID_ID, damageType == DAMAGE_HEALING))
				continue;
			if (source != nullptr)
			{
				// anytime something is designated as the "primary victim" (ie, the direct target
				// of the weapon), we ignore all the "affects" flags.
				if (curVictim != primaryVictim)
				{

					if( (affects & WEAPON_KILLS_SELF) && source == curVictim )
					{
						killSelf = true;
					}
					else
					{

						// should object ever be allowed to damage themselves? methinks not...
						// exception: a few weapons allow this (eg, for suicide bombers).
						if( (affects & WEAPON_AFFECTS_SELF) == 0 )
						{
							// Remember that source is a missile for some units, and they don't want to injure them'selves' either
							if( source == curVictim || source->getProducerID() == curVictim->getID() )
							{
								//DEBUG_LOG(("skipping damage done to SELF..."));
								continue;
							}
						}

						if( affects & WEAPON_DOESNT_AFFECT_SIMILAR )
						{
							//This means we probably are affecting allies, but don't want to kill nearby members that are the same type as us.
							//A good example are a group of terrorists blowing themselves up. We don't want to cause a domino effect that kills
							//all of them.
							if( source->getTemplate()->isEquivalentTo(curVictim->getTemplate()) && source->getRelationship( curVictim ) == ALLIES )
							{
								continue;
							}
						}

						if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) != 0 && RA3ObjectExtension::isAirborne( curVictim ))	// (713950)
						{
							continue;
						}

						/*
							The idea here is: if its our ally(/enemies), AND it's not the direct target, AND the weapon doesn't
							do radius-damage to allies(/enemies)... skip it.
						*/
						Relationship r = curVictim->getRelationship(source);
						Int requiredMask;
						if (r == ALLIES)
							requiredMask = WEAPON_AFFECTS_ALLIES;
						else if (r == ENEMIES)
							requiredMask = WEAPON_AFFECTS_ENEMIES;
						else /* r == NEUTRAL */
							requiredMask = WEAPON_AFFECTS_NEUTRALS;

						if( !(affects & requiredMask) )
						{
							//Skip if we aren't affected by this weapon.
							continue;
						}
					}
				}
			}

			DamageInfo damageInfo;
			damageInfo.in.m_damageType = damageType;
			damageInfo.in.m_deathType = deathType;
			damageInfo.in.m_sourceID = sourceID;
			damageInfo.in.m_sourcePlayerMask = 0;
			damageInfo.in.m_damageStatusType = damageStatusType;

			Coord3D damageDirection;
			damageDirection.zero();
			if( curVictim && source )
			{
				damageDirection.set( *curVictim->getPosition() );
				damageDirection.sub( *source->getPosition() );
			}

			Real allowedAngle = getRadiusDamageAngle();
			if( allowedAngle < PI )
			{
				if( curVictim == nullptr  ||  source == nullptr )
					continue; // We are directional damage, but can't figure out our direction.  Just bail.

				// People can only be hit in a cone oriented as the firer is oriented
				Vector3 sourceVector = source->getTransformMatrix()->Get_X_Vector();
				Vector3 damageVector(damageDirection.x, damageDirection.y, damageDirection.z);
				sourceVector.Normalize();
				damageVector.Normalize();

				// These are now normalized, so the dot productis actually the Cos of the angle they form
				// A smaller Cos would mean a more obtuse angle
				if( Vector3::Dot_Product(sourceVector, damageVector) < Cos(allowedAngle) )
					continue;// Too far to the side, can't hurt them.
			}

			// Grab the vector between the source object causing the damage and the victim in order that we can
			// simulate a shockwave pushing objects around
			damageInfo.in.m_shockWaveAmount = m_shockWaveAmount;
			if (damageInfo.in.m_shockWaveAmount > 0.0f)
			{
				// Calculate the vector of the shockwave
				Coord3D shockWaveVector = damageDirection;

				// Guard against zero vector. Make vector straight up if that is the case
				if (fabs(shockWaveVector.x) < WWMATH_EPSILON &&
						fabs(shockWaveVector.y) < WWMATH_EPSILON &&
						fabs(shockWaveVector.z) < WWMATH_EPSILON)
				{
					shockWaveVector.z = 1.0f;
				}

				// Populate the damage information with the shockwave information
				damageInfo.in.m_shockWaveVector = shockWaveVector;
				damageInfo.in.m_shockWaveRadius = m_shockWaveRadius;
				damageInfo.in.m_shockWaveTaperOff = m_shockWaveTaperOff;
			}

      if (source && source->getControllingPlayer()) {
				damageInfo.in.m_sourcePlayerMask = source->getControllingPlayer()->getPlayerMask();
			}
			// note, don't bother with damage multipliers here...
			// that's handled internally by the attemptDamage() method.
			damageInfo.in.m_amount = (curVictimDistSqr <= primaryRadiusSqr) ? primaryDamage : secondaryDamage;

			if( killSelf )
			{
				//Deal enough damage to kill yourself. I thought about getting the current health and applying
				//enough unresistable damage to die... however it's possible that we have different types of
				//deaths based on damage type and/or the possibility to resist certain damage types and
				//surviving -- so instead, I'm blindly inflicting a very high value of the intended damage type.
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				//BodyModuleInterface* body = curVictim->getBodyModule();
				//if( body )
				//{
				//	Real curVictimHealth = curVictim->getBodyModule()->getHealth();
				//	damageInfo.in.m_amount = __max( damageInfo.in.m_amount, curVictimHealth );
				//}
			}

			// if the damage-dealer is a projectile, designate the damage as done by its launcher, not the projectile.
			// this is much more useful for the AI...
			if (source && source->isKindOf(KINDOF_PROJECTILE))
			{
				for (BehaviorModule** u = source->getBehaviorModules(); *u; ++u)
				{
					ProjectileUpdateInterface* pui = (*u)->getProjectileUpdateInterface();
					if (pui != nullptr)
					{
						damageInfo.in.m_sourceID = pui->projectileGetLauncherID();
						break;
					}
				}
			}

			RA3DamageWeaponScope weaponScope(this);
			curVictim->attemptDamage(&damageInfo);
			//DEBUG_ASSERTLOG(damageInfo.out.m_noEffect, ("WeaponTemplate::dealDamageInternal: dealt to %s %08lx: attempted %f, actual %f (%f)",
			//	curVictim->getTemplate()->getName().str(),curVictim,
			//	damageInfo.in.m_amount, damageInfo.out.m_actualDamageDealt, damageInfo.out.m_actualDamageClipped));
		}
	}
	else
	{
		DEBUG_CRASH(("projectile weapons should never get dealDamage called directly"));
	}
}

//-------------------------------------------------------------------------------------------------
/** what is due of the damage that is no record of its victim's body. Red Alert 3 queues none: a shot hits as it is fired (75A5D0, E1:
	RA3WeaponTemplate::strikeShot), and a nugget's delay makes records (75B330, 7ADC50, 742E30 -> 78E360: RA3WeaponEffectNugget::fixVictims marks each).
	Command & Conquer 3's, Uprising's own weapons', and with CSE_RA3_SPEED_DELAY_OLD, CSE_RA3_DELAY_VICTIMS_OLD, CSE_RA3_DELAY_RECORD_OLD or
	CSE_RA3_DELAY_RECORD_PHASE_OLD at 1 */
void RA3WeaponTemplateStore::dealUnrecorded( UnsignedInt now )
{
	for (std::list<DelayedDamage>::iterator next = m_delayed.begin(); next != m_delayed.end(); )
	{
		if (next->m_ra3Record || now < next->m_delayDamageFrame)
		{
			++next;
			continue;
		}
		ra3DealDelayed( *next );		// (it may queue more, at the end)
		next = m_delayed.erase( next );
	}
}
