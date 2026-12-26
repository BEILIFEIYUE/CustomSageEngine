// RA3WeaponSetOld.inl -- what a weapon set still does as Zero Hour's: for Command & Conquer 3's and Kane's Wrath's games, a set without Red Alert 3's
// slots, and the switches named beside each. Included at the end of RA3WeaponSet.cpp

//-------------------------------------------------------------------------------------------------
/// (GGC_RA3_VICTIM_CLASSES_OLD=1, Command & Conquer 3's games) Zero Hour's
static Int getZeroHourVictimAntiMask(const Object* victim)
{
	if( victim->isKindOf( KINDOF_SMALL_MISSILE ) )
	{
		//All missiles are also projectiles!
		return WEAPON_ANTI_SMALL_MISSILE;
	}
	else if( victim->isKindOf( KINDOF_BALLISTIC_MISSILE ) )
	{
		return WEAPON_ANTI_BALLISTIC_MISSILE;
	}
	else if( victim->isKindOf( KINDOF_PROJECTILE ) )
	{
		return WEAPON_ANTI_PROJECTILE;
	}
	else if( victim->isKindOf( KINDOF_MINE ) || victim->isKindOf( KINDOF_DEMOTRAP ) )
	{
		return WEAPON_ANTI_MINE | WEAPON_ANTI_GROUND;
	}
	else if( victim->isAirborneTarget() )
	{
		if( victim->isKindOf( KINDOF_VEHICLE ) )
		{
			return WEAPON_ANTI_AIRBORNE_VEHICLE;
		}
		else if( victim->isKindOf( KINDOF_INFANTRY ) )
		{
			return WEAPON_ANTI_AIRBORNE_INFANTRY;
		}
		else if( victim->isKindOf( KINDOF_PARACHUTE ) )
		{
			return WEAPON_ANTI_PARACHUTE;
		}
		else if( !victim->isKindOf( KINDOF_UNATTACKABLE ) )
		{
			DEBUG_CRASH( ("Object %s is being targeted as airborne, but is not infantry, nor vehicle. Is this legit? -- tell Kris", victim->getTemplate()->getName().str() ) );
		}
		return 0;
	}
	else
	{
		return WEAPON_ANTI_GROUND;
	}
}

//-------------------------------------------------------------------------------------------------
/** What a weapon must be able to target to target this victim. OpenCNC: for weapon sets with Red Alert 3's
	weapons (ra3), also Red Alert 3's class of what is not in the air (Weapon.h, WEAPON_ANTI_RA3_SURFACE):
	a building, a unit on the water, one under it, a unit on land; and infantry or vehicle. Zero Hour's weapons never have
	those bits, so what they can target does not change. */
static Int getVictimAntiMaskOld(const Object *victim, Bool ra3)
{
	Int mask = getZeroHourVictimAntiMask(victim);
	if (!ra3 || victim->isKindOf(KINDOF_PROJECTILE) || victim->isKindOf(KINDOF_SMALL_MISSILE) ||
		victim->isKindOf(KINDOF_BALLISTIC_MISSILE))
		return mask;
	// (R11.2 (3)) Red Alert 3's classes, as its data uses them: a building on land is ANTI_GROUND too (the Riptide's and
	// the dolphin's torpedoes forbid ANTI_GROUND to keep off buildings on land), one on the water ANTI_WATER; a vehicle in
	// the air is ANTI_VEHICLE too (the terror drone forbids ANTI_AIRBORNE_VEHICLE to keep off aircraft), infantry
	// ANTI_INFANTRY. GGC_RA3_ANTI_OLD=1: as before (a building only ANTI_STRUCTURE, the air nothing more)
	const Bool old = RA3WeaponSet::ra3AntiOld();
	// (R11.2 (4)) as the original's code has them (IDA round 5, 0x711780): in the air a vehicle or an aircraft is
	// AIRBORNE_VEHICLE and VEHICLE, else infantry AIRBORNE_INFANTRY and INFANTRY; one lifted (LIFTED_INTO_AIR) also
	// LIFTED_GROUND_UNIT; a building no INFANTRY or VEHICLE; on the ground INFANTRY, else VEHICLE (not both).
	// GGC_RA3_ANTI2_OLD=1: as R11.2 (3)
	const Bool old2 = GGC_LOGIC_ENV("GGC_RA3_ANTI2_OLD") && GGC_LOGIC_ENV("GGC_RA3_ANTI2_OLD")[0] == '1';
	if (victim->isAirborneTarget())
	{
		if (!old && !old2)
		{
			static const Int LIFTED = RA3WeaponStatuses::statusIndex("LIFTED_INTO_AIR");
			if (RA3WeaponStatuses::isOn(victim, LIFTED))
				mask |= WEAPON_ANTI_LIFTED_GROUND_UNIT;
			if (victim->isKindOf(KINDOF_VEHICLE) || victim->isKindOf(KINDOF_AIRCRAFT))
				mask = (mask & ~(WEAPON_ANTI_AIRBORNE_INFANTRY | WEAPON_ANTI_PARACHUTE)) | WEAPON_ANTI_AIRBORNE_VEHICLE | WEAPON_ANTI_VEHICLE;
			else if (victim->isKindOf(KINDOF_INFANTRY))
				mask |= WEAPON_ANTI_AIRBORNE_INFANTRY | WEAPON_ANTI_INFANTRY;
		}
		else if (!old)
		{
			if (victim->isKindOf(KINDOF_INFANTRY))
				mask |= WEAPON_ANTI_INFANTRY;
			if (victim->isKindOf(KINDOF_VEHICLE))
				mask |= WEAPON_ANTI_VEHICLE;
		}
		return mask;
	}
	const Coord3D *pos = victim->getPosition();
	// (R11.2 (6)) under the water, on it, a building, on land, as the original has them (0x711780): SUBMERGED its status
	// (the submarines' locomotors set it, Locomotor::handleBehaviorZ); on the water its status SURFACED or
	// SURFACED_IMMOBILE, or its locomotor is a water one (Locomotor::isRA3OnWater); else a building (on land or on the
	// water); else on land. Then infantry, or a vehicle. GGC_RA3_SUBMERGE_OLD=1: by its height and the ground under it
	if (!old && !old2 && !RA3Locomotor::ra3SubmergeOld())
	{
		static const Int SUBMERGED = RA3WeaponStatuses::statusIndex("SUBMERGED");
		static const Int SURFACED = RA3WeaponStatuses::statusIndex("SURFACED");
		static const Int SURFACED_IMMOBILE = RA3WeaponStatuses::statusIndex("SURFACED_IMMOBILE");
		static const Int OVER_WATER_ST = RA3WeaponStatuses::statusIndex("OVER_WATER");
		const char *waterAntiOld = GGC_LOGIC_ENV("GGC_RA3_WATER_ANTIMASK_SWEEP_OLD");
		const Bool waterAntiFix = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(waterAntiOld != nullptr && waterAntiOld[0] == '1');
		const AIUpdateInterface *ai = victim->getAI();
		const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
		const RA3Locomotor *loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
		const Bool posIsWater = TheTerrainLogic && pos && TheTerrainLogic->isUnderwater(pos->x, pos->y);
		const Bool locoOnWaterNow = (loco && loco->isRA3OnWater()) &&
			(!waterAntiFix || posIsWater || RA3WeaponStatuses::isOn(victim, OVER_WATER_ST) ||
			 (loco->getLegalSurfaces() & LOCOMOTORSURFACE_GROUND) == 0);
		if (RA3WeaponStatuses::isOn(victim, SUBMERGED))
			mask |= WEAPON_ANTI_SUBMERGED;
		else if (RA3WeaponStatuses::isOn(victim, SURFACED) || RA3WeaponStatuses::isOn(victim, SURFACED_IMMOBILE) ||
		         locoOnWaterNow)
			mask |= WEAPON_ANTI_WATER;
		else if (victim->isKindOf(KINDOF_STRUCTURE))
			return mask | WEAPON_ANTI_STRUCTURE |
			       (TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND);
		else
			mask |= WEAPON_ANTI_LAND;
		if (victim->isKindOf(KINDOF_INFANTRY))
			mask |= WEAPON_ANTI_INFANTRY;
		else if (victim->isKindOf(KINDOF_VEHICLE))
			mask |= WEAPON_ANTI_VEHICLE;
		return mask;
	}
	if (victim->isKindOf(KINDOF_STRUCTURE))
	{
		mask |= WEAPON_ANTI_STRUCTURE;
		if (!old)
			mask |= TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND;
		if (!old && !old2)
			return mask;
	}
	else if (TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y))
	{
		// (R5.6) under the surface (a submarine down at its depth: Object's height is above the sea), else on it
		const Real RA3_SUBMERGED_DEPTH = 10.0f;
		mask |= victim->getHeightAboveTerrain() < -RA3_SUBMERGED_DEPTH ? WEAPON_ANTI_SUBMERGED : WEAPON_ANTI_WATER;
	}
	else
		mask |= WEAPON_ANTI_LAND;
	if (victim->isKindOf(KINDOF_INFANTRY))
		mask |= WEAPON_ANTI_INFANTRY;
	if (victim->isKindOf(KINDOF_VEHICLE) && (old || old2 || !victim->isKindOf(KINDOF_INFANTRY)))
		mask |= WEAPON_ANTI_VEHICLE;
	return mask;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSet::isAnyWithinTargetPitch(const Object* obj, const Object* victim) const
{
	if (!m_hasPitchLimit)
		return true;

	for( Int i = 0; i < RA3_WEAPONSLOT_COUNT;	i++ )
	{
		const RA3Weapon* weapon = m_weapons[ i ];
		if (weapon && weapon->isWithinTargetPitch(obj, victim))
		{
			return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
//This is formerly the 2nd half of getAbleToAttackSpecificObject
//This function is responsible for determining if our object is physically capable of attacking the target and it
//supports both victim or position.
CanAttackResult RA3WeaponSet::ableAgainstOld( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot ) const
{
	//First determine if we are attacking an object or the ground and get the
	//appropriate weapon anti mask.
	WeaponAntiMaskType targetAntiMask;
	const char *waterAntiOld = GGC_LOGIC_ENV("GGC_RA3_WATER_ANTIMASK_SWEEP_OLD");
	const Bool waterAntiFix = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(waterAntiOld != nullptr && waterAntiOld[0] == '1');
	if( victim )
	{
		//Attacking a specific object -- get the victim's anti weapon mask!
		targetAntiMask = (WeaponAntiMaskType)getVictimAntiMask( victim, (m_totalAntiMask & WEAPON_ANTI_RA3_SURFACE) != 0 );

		//Make sure that the pos matches the victim!
		pos = victim->getPosition();
	}
	else
	{
		//Attacking the ground/water coordinate (IDA 0x007421B0: water point -> ANTI_WATER, dry land -> ANTI_GROUND | ANTI_LAND).
		targetAntiMask = WEAPON_ANTI_GROUND;
		if (m_totalAntiMask & WEAPON_ANTI_RA3_SURFACE)
		{
			if (waterAntiFix && pos != nullptr)
			{
				const Bool posOnWater = TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y);
				targetAntiMask = (WeaponAntiMaskType)(posOnWater ? WEAPON_ANTI_WATER : (WeaponAntiMaskType)(WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND));
			}
			else
			{
				targetAntiMask = (WeaponAntiMaskType)(targetAntiMask | WEAPON_ANTI_LAND | WEAPON_ANTI_WATER);
			}
		}
	}


	// Special Case test for turreted weapons on buildings... since they cannot move, they must be within range of target
	//Kris: Actually -- let's just do this for all immobile objects. If we can give it orders to attack, then we must check
	// the range anyways. This will also fix stinger soldiers.
	//Kris: ***NOTE*** KINDOF_SPAWNS_ARE_THE_WEAPONS was added here because initially I tried to get this to work by
	//      making stinger soldiers immobile. However, doing so prevents them from attacking because they can't turn without
	//      a locomotor! In anycase, the stinger site when ordered to attack will pass the spawn member closest to the target
	//      to this function for evaluation in it's place. So to get that code into this area, giving it the kindof bit will
	//      accomplish that. This is fine because only these two units have this set. Should that change in the future, this
	//      will need re-evaluation (can be solved with a new kindof).
	//
	// srj sez: contained soldiers are a lot like turrets in this sense. they should only attempt to acquire targets
	// within range, even if their container is mobile. otherwise they end up resetting their mood-check
	// times in odd ways in some cases. hence the getContainedBy() check.
	//Kris: Dec 28 -- Now we're testing this for ALL objects, but we only abort if the object is immobile. We'll use the
	//		  information later to determine if the unit must move before firing (cursor reasons).
	Bool withinAttackRange = FALSE;
	const Object *containedBy = source->getContainedBy();
	Bool hasAWeaponInRange = FALSE;
	Bool hasAWeapon				 = FALSE;
	const char *ykAirOld = GGC_LOGIC_ENV("GGC_RA3_YURIKO_AIRBORNE_KILL_OLD");
	const Bool ra3AllSlotsRange = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(ykAirOld != nullptr && ykAirOld[0] == '1');
	const Int slotEnd = ra3AllSlotsRange ? (Int)RA3_WEAPONSLOT_COUNT : (Int)(RA3_WEAPONSLOT_COUNT - 1);
	for (Int slot = 0; slot < slotEnd; ++slot)
	{
		if (ra3AllSlotsRange && specificSlot != (WeaponSlotType)-1 && slot != (Int)specificSlot)
			continue;
		RA3Weapon *weaponToTestForRange = ra3AllSlotsRange ? m_weapons[ slot ] : m_weapons[ m_curWeapon ];
		if ( weaponToTestForRange )
		{
			hasAWeapon = TRUE;
			if (ra3AllSlotsRange)
			{
				if ((weaponToTestForRange->getAntiMask() & targetAntiMask) == 0 ||
				    (!ra3AntiOld() && (weaponToTestForRange->getForbiddenAntiMask() & targetAntiMask) != 0))
					continue;
			}
			else if ((m_totalAntiMask & targetAntiMask) == 0)//we don't care to check for this weapon
				continue;

			Bool handled = FALSE;
			ContainModuleInterface *contain = containedBy ? containedBy->getContain() : nullptr;
			if( contain && contain->isGarrisonable() && contain->isEnclosingContainerFor( source ))
			{
				// non enclosing garrison containers do not use firepoints. Lorenzen, 6/11/03
				//For contained things, we need to fake-move objects to the best garrison point in order
				//to get precise range checks.
				Coord3D targetPos = *pos;
				Coord3D goalPos;
				if( contain->calcBestGarrisonPosition( &goalPos, &targetPos) )
				{
					withinAttackRange = weaponToTestForRange->isSourceObjectWithGoalPositionWithinAttackRange( source, &goalPos, victim, &targetPos );
					handled = TRUE;
				}
			}
			else if( victim )
				withinAttackRange = weaponToTestForRange->isWithinAttackRange( source, victim );
			else
				withinAttackRange = weaponToTestForRange->isWithinAttackRange( source, pos );
			if( withinAttackRange )
			{
				hasAWeaponInRange = TRUE;
				break;
			}
		}
	}

	if( source->isKindOf( KINDOF_IMMOBILE ) || source->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) || containedBy )
	{
		if ( hasAWeapon && !hasAWeaponInRange && attackType != ATTACK_TUNNEL_NETWORK_GUARD )
			return ATTACKRESULT_INVALID_SHOT;

	}

	CanAttackResult okResult = withinAttackRange ? ATTACKRESULT_POSSIBLE : ATTACKRESULT_POSSIBLE_AFTER_MOVING;


// ----- things we examine about SOURCE to determine legality of attack

	if (hasAnyDamageWeapon())
	{
		if ((m_totalAntiMask & targetAntiMask) == 0)
			return ATTACKRESULT_INVALID_SHOT;

		//If we don't have a victim, we are force attacking a position.
		if( !victim )
		{
			if (waterAntiFix && (m_totalAntiMask & WEAPON_ANTI_RA3_SURFACE) != 0 && !ra3AntiOld())
			{
				Int pFirst = isCurWeaponLocked() ? m_curWeapon : (specificSlot != (WeaponSlotType)-1 ? specificSlot : RA3_WEAPONSLOT_COUNT - 1);
				Int pLast  = isCurWeaponLocked() ? m_curWeapon : (specificSlot != (WeaponSlotType)-1 ? specificSlot : PRIMARY_WEAPON);
				Bool anySlotTakesPos = FALSE;
				for (Int i = pFirst; i >= pLast; --i)
				{
					const RA3Weapon *w = m_weapons[i];
					if (!w)
						continue;
					if ((w->getAntiMask() & targetAntiMask) != 0 && (w->getForbiddenAntiMask() & targetAntiMask) == 0)
					{
						anySlotTakesPos = TRUE;
						break;
					}
				}
				if (!anySlotTakesPos)
					return ATTACKRESULT_INVALID_SHOT;
			}
			return okResult;
		}

		if (!isAnyWithinTargetPitch(source, victim))
			return ATTACKRESULT_INVALID_SHOT;

		Int first, last;
		if( isCurWeaponLocked() )
		{
			first = m_curWeapon;
			last = m_curWeapon;
		}
		else if( specificSlot != (WeaponSlotType)-1 )
		{
			first = specificSlot;
			last = specificSlot;
		}
		else
		{
			first = RA3_WEAPONSLOT_COUNT - 1;
			last = PRIMARY_WEAPON;
		}

		//Check each weapon, until we find one that can do damage (or fail)
		// OpenCNC (R11.2 (3)): of a Red Alert 3 weapon set, one that may target it (the aggregate mask above is not enough
		// with ForbiddenAntiMask)
		// (GGC_RA3_ANTI_OLD=1: as before)
		const Bool ra3Set = (m_totalAntiMask & WEAPON_ANTI_RA3_SURFACE) != 0 && !ra3AntiOld();
		const Bool forcedAttack = isForcedAttack(attackType);
		for( Int i = first; i >= last ; --i )
		{
			RA3Weapon *weapon = m_weapons[ i ];
			if (weapon && ra3Set && !weaponTakes(weapon, source, victim, forcedAttack))
				continue;
			if (weapon && weapon->estimateWeaponDamage( source, victim, forcedAttack ))
			{
				//Kris: Aug 22, 2003
				//Surgical fix so Jarmen Kell doesn't get a targeting cursor on enemy vehicles unless he is in snipe mode.
				if( weapon->getDamageType() == DAMAGE_KILLPILOT && source->isKindOf( KINDOF_HERO ) && m_curWeapon == PRIMARY_WEAPON && specificSlot == (WeaponSlotType)-1 )
				{
					continue;
				}

				return okResult;
			}
		}
	}

	// Do a check to see if we have an occupied container (garrisoned building, transport that allows passengers to fire).
	ContainModuleInterface *contain = source->getContain();
	if (contain && contain->isPassengerAllowedToFire())
	{
		// Loop through each member and if just one of them can attack the specific target, then
		// we are good to go!
		const ContainedItemsList* items = contain->getContainedItemsList();
		if (items)
		{
			for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
			{
				Object* garrisonedMember = *it;
				if( garrisonedMember->isAbleToAttack() )
				{
					CanAttackResult result = garrisonedMember->getAbleToUseWeaponAgainstTarget( attackType, victim, pos, commandSource );
					if( result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING )
					{
						return result;
					}
				}
			}
		}
	}


	// Do a check to see if we have a hive object that has slaved objects.
	SpawnBehaviorInterface* spawnInterface = source->getSpawnBehaviorInterface();
	if( spawnInterface &&
		spawnInterface->getCanAnySlavesUseWeaponAgainstTarget( attackType, victim, pos, commandSource ) == ATTACKRESULT_POSSIBLE )
	{

// srj sez: this bit is intended to fix the situation where you have a stinger site
// selected and get the "attack if I move" cursor against an enemy. since the stinger site can't
// move or fire, you shouldn't really EVER get this cursor for it. and since we just verified above
// that our slaves (the soldiers) can attack correctly, just nork it.
		if (source->isKindOf( KINDOF_IMMOBILE ) &&
				source->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) &&
				okResult == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			okResult = ATTACKRESULT_POSSIBLE;

		return okResult;
	}

	// Oh well... guess not!
	return ATTACKRESULT_INVALID_SHOT;
}

//-------------------------------------------------------------------------------------------------
/// a weapon set without Red Alert 3's groups, and GGC_RA3_CHOICE_OLD=1
Bool RA3WeaponSet::chooseBestOld( const Object *obj, const Object *victim, WeaponChoiceCriteria criteria, CommandSourceType cmdSource )
{
	/*
		1) The first criteria is weapon fitness.  If the object has two weapons that can fire concurrently,
			find the set of weapons that can hit the given target.  If two weapons can hit the given target,
		2) Figure potential damage. If both weapons have the same potential damage (should never happen) then,
		3) Pick one.

		Another consideration is reloading.  A weapon that is not ready to fire right this moment should
		never be returned if there is another weapon that could be fired.  Readiness trumps Criteria.

		Note that this will never result in being locked into a wrong choice (ie "If only I had waited one
		more frame, I would have gotten the better weapon") because the AI is recomputing this choice
		every frame.  Picture a tank with a slow reloading missile and a fast low damage gun.  This function
		will choose the missile, then choose the gun, then want to choose the missile until the gun reloads,
		then choose the gun and go back to wanting to choose the missile, etc
	*/

	Bool found = FALSE;				// A Ready weapon has been found
	Bool foundBackup = FALSE;	// An unready, but valid weapon has been found

	Real longestRange = 0.0f;
	Real bestDamage = 0.0f;
	Real longestRangeBackup = 0.0f;
	Real bestDamageBackup = 0.0f;

	WeaponSlotType currentDecision = PRIMARY_WEAPON;
	WeaponSlotType currentDecisionBackup = PRIMARY_WEAPON;

	// go backwards, so that in the event of ties, the primary weapon is preferred
	for (Int i = RA3_WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON ; --i)
	{
		/*
			First: eliminate the weapons that cannot be used.
		*/

		// no weapon in this slot.
		if (!m_weapons[i])
			continue;

		// weapon not allowed to be specified via this command source.
		CommandSourceMask okSrcs = m_curWeaponTemplateSet->getNthCommandSourceMask((WeaponSlotType)i);
		if( ( okSrcs & (1 << cmdSource) ) == 0 )
		{
			if( !( okSrcs & CMD_DEFAULT_SWITCH_WEAPON ) )
			{
				continue;
			}
		}

		RA3Weapon* weapon = m_weapons[i];
		if (weapon == nullptr)
			continue;

		// No bad wrong!  Being out of range does not mean this weapon can not affect the target!
		// weapon out of range.
//		if (!weapon->isWithinAttackRange(obj, victim))
//			continue;

		// weapon out of ammo.
		if (weapon->getStatus() == OUT_OF_AMMO && !weapon->getAutoReloadsClip())
			continue;

		// weapon not allowed to target this kind of thing.
		// OpenCNC (R11.2 (3)): nor one Red Alert 3 forbids it (ForbiddenAntiMask), nor one whose effects all refuse it
		if (!weaponTakes(weapon, obj, victim, ra3IsTargetForceAttacked(obj, victim)))
			continue;

		if (!weapon->isWithinTargetPitch(obj, victim))
			continue;

		Real damage = weapon->estimateWeaponDamage(obj, victim);
		Real attackRange = weapon->getAttackRange(obj);
		Bool weaponIsReady = (weapon->getStatus() == READY_TO_FIRE);

		const AIUpdateInterface* ai = obj->getAI();
		if (ai && ai->isWeaponSlotOnTurretAndAimingAtTarget((WeaponSlotType)i, victim))
			weaponIsReady = false;

		// OpenCNC: Red Alert 3 picks a slot's weapon by the criteria alone: one that is reloading is kept, not
		// swapped for another one that is ready (NoInterleavedFiring)
		if (m_curWeaponTemplateSet->isNoInterleavedFiring())
			weaponIsReady = (weapon->getStatus() != OUT_OF_AMMO);

		// weapon would do no damage against this target.
		// exception: 'unresistable' weapons are allowed to do zero damage.
		if (damage <= 0.0f && weapon->getDamageType() != DAMAGE_UNRESISTABLE)
			continue;
		// OpenCNC (R11.1): a Red Alert 3 weapon kept by Zero Hour's exception (the dogs' bite at a tank: issue 34)
		if (damage <= 0.0f && RA3Game::gapLogging() && (weapon->getAntiMask() & WEAPON_ANTI_RA3_SURFACE) != 0)
			RA3Game::gapNote("rule", "zero damage estimate kept (UNRESISTABLE: Zero Hour's exception)", weapon->getName().str());

		/*
			now that we've eliminated the impossible ones, let's decide which
			one we will prefer.
		*/

		/*
			if a weapon matches the magic "preferred" bits, it's ALWAYS preferred over other weapons, regardless
			of actual damage/range. (eg, the Comanche cannon, which is always preferred against infantry, rather
			than its antitank missiles.) we accomplish this cheesily, by magnifying the damage/range, and by declaring
			the weapon "ready" in a more liberal manner.
		*/
		const KindOfMaskType& preferredAgainst = m_curWeaponTemplateSet->getNthPreferredAgainstMask((WeaponSlotType)i);
		if (KINDOFMASK_ANY_SET(preferredAgainst) && victim->isKindOfMulti(preferredAgainst, KINDOFMASK_NONE))
		{
			const Real HUGE_DAMAGE = 1e10;		// wow, that's a lot of damage.
			const Real HUGE_RANGE = 1e10;
			damage = HUGE_DAMAGE;
			attackRange = HUGE_RANGE;
			// preferred weapons are also kept if they are merely reloading. (if out of ammo, we can punt.)
			weaponIsReady = (weapon->getStatus() != OUT_OF_AMMO);
		}

		switch (criteria)
		{
			case PREFER_MOST_DAMAGE:
				if( !weaponIsReady )
				{
					// If this weapon is not ready, the best it can do is qualify as the Best Backup choice
					if (damage >= bestDamageBackup)
					{
						bestDamageBackup = damage;
						currentDecisionBackup = (WeaponSlotType)i;
						foundBackup = true;
					}
				}
				else
				{
					if (damage >= bestDamage)
					{
						bestDamage = damage;
						currentDecision = (WeaponSlotType)i;
						found = true;
					}
				}
				break;
			case PREFER_LONGEST_RANGE:
				{
					if( !weaponIsReady )
					{
						if (attackRange > longestRangeBackup)
						{
							longestRangeBackup = attackRange;
							currentDecisionBackup = (WeaponSlotType)i;
							foundBackup = true;
						}
					}
					else
					{
						if (attackRange > longestRange)
						{
							longestRange = attackRange;
							currentDecision = (WeaponSlotType)i;
							found = true;
						}
					}
				}
				break;
		}
	}

	if ( found )
	{
		// If we found a good best one, then just use it
		m_curWeapon = currentDecision;
	}
	else if ( foundBackup )
	{
		// No ready weapon was found, so return the most suitable unready one.
		m_curWeapon = currentDecisionBackup;
		found = TRUE;
	}
	else
	{
		// No weapon at all was found, so we go back to primary.
		m_curWeapon = PRIMARY_WEAPON;
	}

	//DEBUG_LOG(("WeaponSet::chooseBestWeaponForTarget -- changed curweapon to %s",getCurWeapon()->getName().str()));

	return found;
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_WEAPON_LOCK_OLD=1, Command & Conquer 3's games
Bool RA3WeaponSet::lockWeaponOld( WeaponSlotType weaponSlot, WeaponLockType lockType )
{
	if (lockType == NOT_LOCKED)
	{
		DEBUG_CRASH(("calling setWeaponLock with NOT_LOCKED, so I am doing nothing... did you mean to use releaseWeaponLock()?"));
		return false;
	}

	// Verify the asked for weapon exists , choose it, and then lock it as chosen until unlocked
	// the old code was just plain wrong. (look at it in perforce and you'll see...)
	if (m_weapons[weaponSlot] != nullptr)
	{
		if( lockType == LOCKED_PERMANENTLY )
		{
			m_curWeapon = weaponSlot;
			m_curWeaponLockedStatus = lockType;
			//DEBUG_LOG(("WeaponSet::setWeaponLock permanently -- changed curweapon to %s",getCurWeapon()->getName().str()));
		}
		else if( lockType == LOCKED_TEMPORARILY && m_curWeaponLockedStatus != LOCKED_PERMANENTLY )
		{
			m_curWeapon = weaponSlot;
			m_curWeaponLockedStatus = lockType;
			//DEBUG_LOG(("WeaponSet::setWeaponLock temporarily -- changed curweapon to %s",getCurWeapon()->getName().str()));
		}

		return true;
	}

	DEBUG_CRASH(("setWeaponLock: weapon %d not found (missing an upgrade?)", (Int)weaponSlot));
	return false;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM / SLOT_BODY_AIM: R51-29 = R51C-29-3, 759DF0 asks its slot's aim
	before the request, 759FE9-759FF5 slot vt+0x40, E2; a turret slot's 6DBFF0 -> 835540 (its turret machine in 3 or 10 at this target), a
	base slot's 712EE0 (the body's angle to the target within max(AcceptableAimDelta, 0.035), 0.3 HELD), E2 + E1; skipped (759FBD-759FE7) for
	an INFANTRY one INSIDE_GARRISON or a HORDE one (no such KindOf in ours, none in the data)) an independent slot's weapon may fire at victim:
	a slot turret aims its slot (RA3AIUpdateInterface::ra3SlotTurretAimedAt); else a hardpoint's slot (RA3SlotOf ... HARDPOINT) when the body
	faces the victim (SLOT_BODY_AIM); else (a turret slot without a turret of its own: past the third; an older import with no RA3SlotOf)
	as before. GGC_RA3_SLOT_TURRET_AIM_OLD=1 (and rules 3): as before; GGC_RA3_SLOT_BODY_AIM_OLD=1: the hardpoints' slots as before.
	GGC_RA3_SLOT_TURRET_LOG=1: [slotturret] for each test made (prints only) */
//-------------------------------------------------------------------------------------------------
static Bool ra3SlotAimPasses(const RA3WeaponTemplateSet *set, Object *source, Int slot, const RA3Weapon *weapon, const Object *victim)
{
	// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": SCAN, R52A-22) a slot turret's own target's round
	// (RA3AIUpdateInterface::ra3FireSlotTurretsOwn): that turret's slot alone
	if (RA3AIUpdateInterface::s_ra3OnlySlotTurret != 0 &&
			(set == nullptr || set->getRA3SlotId((WeaponSlotType)slot) != RA3AIUpdateInterface::s_ra3OnlySlotTurret))
		return FALSE;
	if (set == nullptr || !RA3TurretAI::ra3SlotTurretsOn())
		return TRUE;
	if (source->isKindOf(KINDOF_INFANTRY) && RA3WeaponStatuses::isOn(source, "INSIDE_GARRISON"))
		return TRUE;
	static const Bool s_log = getenv("GGC_RA3_SLOT_TURRET_LOG") != nullptr && getenv("GGC_RA3_SLOT_TURRET_LOG")[0] == '1';
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(source);
	if (ai != nullptr && ai->ra3HasSlotTurretFor((WeaponSlotType)slot))
	{
		const Bool aimed = ai->ra3SlotTurretAimedAt((WeaponSlotType)slot, victim);
		if (s_log)
			fprintf(stderr, "[slotturret] f%u %u %s: slot %d (RA3 slot %d) %s at %u: its turret %s\n", TheGameLogic->getFrame(),
				(unsigned)source->getID(), source->getTemplate()->getName().str(), slot, set->getRA3SlotId((WeaponSlotType)slot),
				weapon->getName().str(), (unsigned)victim->getID(), aimed ? "aimed: fires" : "not aimed: held");
		return aimed;
	}
	if (ai != nullptr && !set->isRA3HardpointSlot((WeaponSlotType)slot) && RA3AIUpdateInterface::rauMultiTurretOn(source))
		return ai->ra3MainTurretSlotAimedAt((WeaponSlotType)slot, victim);
	const char *bodyOld = GGC_LOGIC_ENV("GGC_RA3_SLOT_BODY_AIM_OLD");
	if (!set->isRA3HardpointSlot((WeaponSlotType)slot) || (bodyOld != nullptr && bodyOld[0] == '1'))
		return TRUE;
	Real tolerance = weapon->getAimDelta();
	if (tolerance < 0.035f)
		tolerance = 0.035f;
	// (as RA3FsmTable's bodyAimed, E148 HELD: 712EE0's 0.30 with the owner HELD)
	const char *heldOld = GGC_LOGIC_ENV("GGC_RA3_HELD_BODYAIM_OLD");
	if (tolerance < 0.3f && !(heldOld != nullptr && heldOld[0] == '1') && source->isDisabledByType(DISABLED_HELD))
		tolerance = 0.3f;
	Real angle = ThePartitionManager->getRelativeAngle2D(source, victim);
	// (712EE0's end, E1) one with an AimDirection to the side: the victim has to be there. GGC_RA3_SLOT_AIM_ASIDE_OLD=1: in front all the same
	const char *asideOld = GGC_LOGIC_ENV("GGC_RA3_SLOT_AIM_ASIDE_OLD");
	const Real aside = weapon->getTemplate()->getRA3AimAside();
	if (aside > 0.0f && !Sage::tiberiumGame() && !(asideOld != nullptr && asideOld[0] == '1'))
		angle = normalizeAngle(angle - aside);
	const Bool faces = fabs(angle) <= tolerance;
	if (s_log)
		fprintf(stderr, "[slotturret] f%u %u %s: slot %d (RA3 slot %d, a hardpoint) %s at %u: the body %.1f deg off, at most %.1f: %s\n",
			TheGameLogic->getFrame(), (unsigned)source->getID(), source->getTemplate()->getName().str(), slot,
			set->getRA3SlotId((WeaponSlotType)slot), weapon->getName().str(), (unsigned)victim->getID(), angle * 57.29578f,
			tolerance * 57.29578f, faces ? "fires" : "held");
	return faces;
}

//-------------------------------------------------------------------------------------------------
static Bool ra3SlotAimPassesPos(const RA3WeaponTemplateSet *set, Object *source, Int slot, const RA3Weapon *weapon, const Coord3D *pos)
{
	if (RA3AIUpdateInterface::s_ra3OnlySlotTurret != 0 &&
			(set == nullptr || set->getRA3SlotId((WeaponSlotType)slot) != RA3AIUpdateInterface::s_ra3OnlySlotTurret))
		return FALSE;
	if (set == nullptr || !RA3TurretAI::ra3SlotTurretsOn() || pos == nullptr)
		return TRUE;
	if (source->isKindOf(KINDOF_INFANTRY) && RA3WeaponStatuses::isOn(source, "INSIDE_GARRISON"))
		return TRUE;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(source);
	if (ai != nullptr && ai->ra3HasSlotTurretFor((WeaponSlotType)slot))
		return ai->ra3SlotTurretAimedAtPos((WeaponSlotType)slot, pos);
	const char *bodyOld = GGC_LOGIC_ENV("GGC_RA3_SLOT_BODY_AIM_OLD");
	if (!set->isRA3HardpointSlot((WeaponSlotType)slot) || (bodyOld != nullptr && bodyOld[0] == '1'))
		return TRUE;
	Real tolerance = weapon->getAimDelta();
	if (tolerance < 0.035f)
		tolerance = 0.035f;
	const char *heldOld = GGC_LOGIC_ENV("GGC_RA3_HELD_BODYAIM_OLD");
	if (tolerance < 0.3f && !(heldOld != nullptr && heldOld[0] == '1') && source->isDisabledByType(DISABLED_HELD))
		tolerance = 0.3f;
	const Real angle = ThePartitionManager->getRelativeAngle2D(source, pos);
	return fabs(angle) <= tolerance;
}

//-------------------------------------------------------------------------------------------------
/** The slots that are not independent are alternatives (the current weapon is one of them); each independent slot is a group of its own. Every weapon of
	another group than the current weapon's that is ready, may target the victim and reaches it fires at it (without waiting for a turret or an aiming delay) */
void RA3WeaponSet::fireOthersOld( Object *source, Object *victim )
{
	const UnsignedInt independent = getIndependentSlots();
	auto group = [independent](Int slot) { return (independent >> slot & 1) ? slot + 1 : 0; };
	const Bool onlySlotOwn = (RA3AIUpdateInterface::s_ra3OnlySlotTurret != 0 && RA3AIUpdateInterface::rauMultiTurretOn(source));
	// (R11.2 (5)) Red Alert 3's slots: each fires the weapon it chooses (ra3ChooseInGroup)
	if (m_curWeaponTemplateSet && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld())
	{
		const Int current = m_curWeaponTemplateSet->getRA3Group(m_curWeapon);
		for (Int g = 0; g < RA3_WEAPONSLOT_COUNT; ++g)
		{
			if (!onlySlotOwn && g == current)
				continue;
			Bool chosen = FALSE;
			const CommandSourceType indepCmdSrc = ra3IsTargetForceAttacked(source, victim) ? CMD_FROM_PLAYER : CMD_FROM_AI;
			const Int slot = ra3ChooseInGroup(g, source, victim, indepCmdSrc, chosen);
			if (!chosen || (!onlySlotOwn && slot == m_curWeapon))
				continue;
			RA3Weapon *weapon = m_weapons[slot];
			if (!weapon || weapon->getStatus() != READY_TO_FIRE)
				continue;
			if (!weapon->isWithinAttackRange(source, victim) || !weapon->isWithinTargetPitch(source, victim))
				continue;
			// OpenCNC (rules 4, Route 1 R1-2 TURRET_ABILITY_ACTIVE: 0x759DF0 -> 0x6FB7A0(owner, slot->getTurretChooser()), E1 + E2)
			if (RA3AIUpdateInterface::of(source) != nullptr && !RA3AIUpdateInterface::of(source)->ra3WeaponSlotAllowsFireInAbility((WeaponSlotType)slot))
				continue;
			// OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM / SLOT_BODY_AIM: 759DF0's slot aim) its turret aimed, or the body (ra3SlotAimPasses)
			if (!ra3SlotAimPasses(m_curWeaponTemplateSet, source, slot, weapon, victim))
				continue;
			weapon->fireWeapon(source, victim);
			source->notifyFiringTrackerShotFired(weapon, victim->getID());
		}
		return;
	}
	const Int currentGroup = group(m_curWeapon);
	for (Int slot = 0; slot < RA3_WEAPONSLOT_COUNT; ++slot)
	{
		RA3Weapon *weapon = m_weapons[slot];
		if (!weapon || (!onlySlotOwn && (slot == m_curWeapon || group(slot) == currentGroup)))
			continue;
		if (weapon->getStatus() != READY_TO_FIRE)
			continue;
		if (!weaponTakes(weapon, source, victim, ra3IsTargetForceAttacked(source, victim)))
			continue;
		if (!weapon->isWithinAttackRange(source, victim) || !weapon->isWithinTargetPitch(source, victim))
			continue;
		// (E254, SLOT_TURRET_AIM / SLOT_BODY_AIM) as above
		if (!ra3SlotAimPasses(m_curWeaponTemplateSet, source, slot, weapon, victim))
			continue;
		weapon->fireWeapon(source, victim);
		source->notifyFiringTrackerShotFired(weapon, victim->getID());
	}
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSet::fireOthersOld( Object *source, const Coord3D *pos )
{
	const Int pointMask = (TheTerrainLogic && TheTerrainLogic->isUnderwater(pos->x, pos->y)) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND;
	auto weaponTakesPoint = [pointMask, source](const RA3Weapon *w) -> Bool
	{
		if (!w || !w->getTemplate()->ra3FiringStatusAllows(source))
			return FALSE;
		if ((w->getTemplate()->getForbiddenAntiMask() & pointMask) != 0)
			return FALSE;
		return (w->getAntiMask() & (pointMask | WEAPON_ANTI_GROUND)) != 0;
	};
	if (m_curWeaponTemplateSet && m_curWeaponTemplateSet->hasRA3Groups() && !ra3ChoiceOld())
	{
		const Int current = m_curWeaponTemplateSet->getRA3Group(m_curWeapon);
		for (Int g = 0; g < RA3_WEAPONSLOT_COUNT; ++g)
		{
			if (g == current)
				continue;
			Int chosenSlot = -1;
			for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
			{
				if (m_curWeaponTemplateSet->getRA3Group((WeaponSlotType)i) != g)
					continue;
				const RA3Weapon *w = m_weapons[i];
				if (!weaponTakesPoint(w))
					continue;
				if (chosenSlot < 0 || m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i) == RA3_PREFER_MOST_DAMAGE ||
				    m_curWeaponTemplateSet->getRA3Criteria((WeaponSlotType)i) == RA3_PREFER_GRAB_OVER_DAMAGE)
					chosenSlot = i;
			}
			if (chosenSlot < 0 || chosenSlot == m_curWeapon)
				continue;
			RA3Weapon *weapon = m_weapons[chosenSlot];
			if (!weapon || weapon->getStatus() != READY_TO_FIRE)
				continue;
			if (!weapon->isWithinAttackRange(source, pos))
				continue;
			if (RA3AIUpdateInterface::of(source) != nullptr && !RA3AIUpdateInterface::of(source)->ra3WeaponSlotAllowsFireInAbility((WeaponSlotType)chosenSlot))
				continue;
			if (!ra3SlotAimPassesPos(m_curWeaponTemplateSet, source, chosenSlot, weapon, pos))
				continue;
			weapon->fireWeapon(source, pos);
			source->notifyFiringTrackerShotFired(weapon, INVALID_ID);
		}
	}
}
