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

// RA3ActionManagerOld.inl -- RA3ActionManager before its steps were Red Alert 3's own (CSE_RA3_ACTION_STEPS_OLD=1, CSE_RA3_ACTION_RULES_OLD=1), and Command &
// Conquer 3's and Kane's Wrath's. Part of RA3ActionManager.cpp; to go with the switches

//-------------------------------------------------------------------------------------------------
ObjectShroudStatus RA3ActionManager::getShroudOutOfReach() const
{
	const Bool fogActions = !CSE_LOGIC_ENV("CSE_RA3_FOGACTIONS") || CSE_LOGIC_ENV("CSE_RA3_FOGACTIONS")[0] != '0';
	return fogActions ? OBJECTSHROUD_SHROUDED : OBJECTSHROUD_FOGGED;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::isOtherSupplyDock( const Object *obj, const Object *dest, Int boxes, Bool &allows ) const
{
	// (Command & Conquer 3: a crystal, for a harvester)
	if( CC3TiberiumCrystalBehavior::of( dest ) != nullptr )
	{
		allows = CC3SupplyTruckAIUpdate::of( obj ) != nullptr;
		return TRUE;
	}
	// (Command & Conquer 3: his own refinery, with something to bring)
	if( CC3SupplyCenterDockUpdate::of( dest ) != nullptr )
	{
		allows = boxes != 0 && dest->getControllingPlayer() == obj->getControllingPlayer();
		return TRUE;
	}
	const RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of( dest );
	const RA3QueueDockBehavior *dock = RA3QueueDockBehavior::of( dest );
	if( oreNode )
		allows = oreNode->hasSupplies() && dest->getRelationship( obj ) != ENEMIES;
	else
		allows = boxes != 0 && dest->getControllingPlayer() == obj->getControllingPlayer();
	return dock != nullptr || (oreNode != nullptr && !allows);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::subduedShutsDoors() const
{
	return !RA3ObjectExtension::freezeTypeOn();
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::judgesParking( const Object *aircraft, const Object *airfield, Bool &parks ) const
{
	if (!RA3ParkingPlaceBehavior::parkingDoorsFilterOn())
		return FALSE;
	for (BehaviorModule** i = airfield->getBehaviorModules(); *i; ++i)
	{
		ParkingPlaceBehaviorInterface* pp = (*i)->getParkingPlaceBehaviorInterface();
		if (pp == nullptr)
			continue;
		if (const RA3ParkingPlaceBehavior *ppb = dynamic_cast<const RA3ParkingPlaceBehavior *>(pp))
		{
			if (!ppb->canParkObject(aircraft))
				continue;
			if (ppb->hasReservedSpace(aircraft->getID()) || ppb->hasEmptySpace())
				return parks = TRUE;
			continue;
		}
		if (aircraft->getControllingPlayer() == airfield->getControllingPlayer())
		{
			if (pp->hasReservedSpace(aircraft->getID()))
				return parks = TRUE;
			if (pp->shouldReserveDoorWhenQueued(aircraft->getTemplate()) && pp->hasAvailableSpaceFor(aircraft->getTemplate()))
				return parks = TRUE;
		}
	}
	parks = FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::entersFactionStructures( const ContainModuleInterface *contain ) const
{
	return RA3OpenContain::isEngineerContain(contain) || RA3OpenContain::isInfiltratorContain(contain) ||
		(RA3TunnelTeleportContain::tunnelTeleportOn() && dynamic_cast<const RA3TunnelTeleportContain *>(contain) != nullptr);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::squadMayEnter( const Object *obj, const Object *container ) const
{
	if( obj->isKindOf( KINDOF_IGNORED_IN_GUI ) &&
			!( RA3HordeContain::enterOn() && RA3HordeContain::isMemberOfOneInside( obj, container ) ) )
		return FALSE;
	return !obj->isKindOf( KINDOF_MOB_NEXUS ) ||
		( RA3HordeContain::of( obj ) && ( RA3HordeContain::takesSquads( container ) || RA3TunnelTeleportContain::of( container ) != nullptr ) );
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::judgesAttack( const Object *obj, const Object *target, CommandSourceType commandSource, AbleToAttackType type, CanAttackResult &result ) const
{
	const RA3HordeContain *horde = RA3HordeContain::of( obj );
	if( horde == nullptr )
		return FALSE;
	if( const RA3HordeContain *enemy = RA3HordeContain::of( target ) )
		target = enemy->getNearestMember( obj );
	// (645BDF, 615F9D, 5FA46E) one of its members speaks for it. CSE_CC3_HORDE_ATTACK_OLD=1: any of them, as before
	if( RA3HordeContain::attackOn() )
	{
		result = TheActionManager->getCanAttackObject( horde->getSpeaker(), target, commandSource, type );
		return TRUE;
	}
	result = ATTACKRESULT_NOT_POSSIBLE;
	for( Int i = 0; target && i < horde->getMemberCount(); ++i )
	{
		const Object *member = TheGameLogic->findObjectByID( horde->getMember( i ) );
		const CanAttackResult r = member ? TheActionManager->getCanAttackObject( member, target, commandSource, type ) : ATTACKRESULT_NOT_POSSIBLE;
		if( r == ATTACKRESULT_POSSIBLE )
		{
			result = r;
			return TRUE;
		}
		if( r == ATTACKRESULT_POSSIBLE_AFTER_MOVING || (r == ATTACKRESULT_INVALID_SHOT && result == ATTACKRESULT_NOT_POSSIBLE) )
			result = r;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::isShroudedForAction( const Object *source, const Object *target, CommandSourceType commandSource ) const
{
	return source && target && source->getControllingPlayer() &&
		source->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN && commandSource != CMD_FROM_SCRIPT &&
		target->getShroudedStatus( source->getControllingPlayer()->getPlayerIndex() ) >= getShroudOutOfReach();
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::canGetRepairedAtOld( const Object *obj, const Object *repairDest, CommandSourceType commandSource )
{

	// sanity
	if( obj == nullptr || repairDest == nullptr )
		return FALSE;

	if( ownRulesOn() )
	{
		// (whatever it is, if it is no aircraft: a vehicle or not, and even one that cannot move)
		if( obj->getRelationship( repairDest ) != ALLIES || obj->isEffectivelyDead() ||
				obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || repairDest->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) ||
				repairDest->testStatus( OBJECT_STATUS_SOLD ) || hasStatus( repairDest, "NOT_IN_WORLD" ) )
			return FALSE;
		if( obj->isKindOf( KINDOF_AIRCRAFT ) ? !obj->isAboveTerrain() || !repairDest->isKindOf( KINDOF_FS_AIRFIELD )
				: !repairDest->isKindOf( KINDOF_REPAIR_PAD ) )
			return FALSE;
		const BodyModuleInterface *hurt = obj->getBodyModule();
		return hurt->getHealth() != hurt->getMaxHealth() && !inFogFor( obj, repairDest, commandSource ) && !inOtherHive( obj, repairDest );
	}

	Relationship r = obj->getRelationship(repairDest);

	// only available by our allies
	if( r != ALLIES )
		return FALSE;

	// dead objects cannot be repaired
	if( obj->isEffectivelyDead() )
		return FALSE;

	// If I can't move, I can't get repaired
	if( !obj->isMobile() )
		return FALSE;

	// nothing can be done with things that are under construction
	if( obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) ||
			repairDest->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		return FALSE;

	// Can't get repaired at something being sold
	if( repairDest->testStatus(OBJECT_STATUS_SOLD) )
		return FALSE;

	// only vehicles can go get repaired at something
	if( obj->isKindOf( KINDOF_VEHICLE ) == FALSE )
		return FALSE;

	// vehicles can only be repaired at something that is designated as a repair pad
	if (obj->isKindOf( KINDOF_AIRCRAFT ))
	{
		// aircraft require an airfield.
		if( !obj->isAboveTerrain() ||
					repairDest->isKindOf( KINDOF_FS_AIRFIELD ) == FALSE )
			return FALSE;
	}
	else
	{
		if( repairDest->isKindOf( KINDOF_REPAIR_PAD ) == FALSE )
			return FALSE;
	}

	// if I am at full health, I can't get repair there
	BodyModuleInterface *body = obj->getBodyModule();
	if( body->getHealth() == body->getMaxHealth() )
		return FALSE;

	// if the target is in the shroud, we can't do anything
	if (isShroudedForAction(obj, repairDest, commandSource))
		return FALSE;

	// all is well, we can be repaired here
	return TRUE;

}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::canTransferSuppliesAtOld( const Object *obj, const Object *transferDest )
{

	// sanity
	if( obj == nullptr || transferDest == nullptr )
		return FALSE;

	if( transferDest->isEffectivelyDead() )
	{
		return FALSE;
	}

	// nothing can be done with things that are under construction
	if( obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) ||
			transferDest->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		return FALSE;

	// Can't transfer at something being sold
	if( transferDest->testStatus(OBJECT_STATUS_SOLD) )
		return FALSE;

	// I must be something with a Supply Transferring AI interface
	const AIUpdateInterface *ai= obj->getAI();
	if( ai == nullptr )
		return FALSE;

	const SupplyTruckAIInterface* supplyTruck = ai->getSupplyTruckAIInterface();
	if( supplyTruck == nullptr )
		return FALSE;

	// (83A5E0: a dest with any disabled bit; 83A560, 83A920: the hive)
	if( ownRulesOn() && ( transferDest->isDisabled() || hasStatus( transferDest, "NOT_IN_WORLD" ) || inOtherHive( obj, transferDest ) ) )
		return FALSE;

	// (ore nodes, crystals, refineries)
	Bool dockAllows = FALSE;
	const Bool otherDock = isOtherSupplyDock( obj, transferDest, supplyTruck->getNumberBoxes(), dockAllows );
	if( otherDock && !dockAllows )
		return FALSE;

	// if he is not a warehouse or a center, then shut the hell up
	if( !otherDock )
		return FALSE;

	// We do not check ClearToApproach, as it is a temporary failure that is handled
	// in the state logic.  This function is for Legality, not conditionals.
	// however, we DO check for the unit to be available (cf Chinook) (srj)
	if (!supplyTruck->isAvailableForSupplying())
		return FALSE;

	// if the target is in the shroud, we can't do anything
//	if (isShroudedForAction(obj, transferDest))
//		return FALSE;
	//Commented out to show it is an intentional difference to most commands.

	// Fogged is okay for player, and anything is okay for AI.
	Player *objPlayer = obj->getControllingPlayer();
	if( objPlayer )
	{
		if( objPlayer->getPlayerType() == PLAYER_HUMAN &&
			transferDest->getShroudedStatus( objPlayer->getPlayerIndex() ) == OBJECTSHROUD_SHROUDED )
		{
			return FALSE;
		}
	}

	// all is well, we can transfer here
	return TRUE;

}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::canDockAtOld( const Object *obj, const Object *dockDest, CommandSourceType commandSource )
{

	if( ownRulesOn() && ( obj->isKindOf( KINDOF_IMMOBILE ) || hasStatus( obj, "IMMOBILE" ) ) )
		return FALSE;

	// look for a dock interface
	DockUpdateInterface *di = nullptr;
	for (BehaviorModule **u = dockDest->getBehaviorModules(); *u; ++u)
	{
		if ((di = (*u)->getDockUpdateInterface()) != nullptr)
			break;
	}
	if( di == nullptr && RA3QueueDockBehavior::of( dockDest ) == nullptr )
		return FALSE;  // no dock at all

/*
	// can't dock if the dock is closed
	if( di->isDockOpen() == FALSE )
		return FALSE;
*/

	// transferring supplies is a valid docking action
	if( canTransferSuppliesAt( obj, dockDest ) == TRUE )
		return TRUE;

	// cannot dock
	return FALSE;

}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::canGetHealedAtOld( const Object *obj, const Object *healDest, CommandSourceType commandSource )
{

	// sanity
	if( obj == nullptr || healDest == nullptr )
		return FALSE;

	Relationship r = obj->getRelationship(healDest);

	// only available by our allies
	if( r != ALLIES )
		return FALSE;

	// dead objects cannot be healed
	if( healDest->isEffectivelyDead() )
		return FALSE;

	// nothing can be done with things that are under construction
	if( obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) ||
			healDest->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		return FALSE;

	// Can't get healed at something being sold
	if( healDest->testStatus(OBJECT_STATUS_SOLD) )
		return FALSE;

	// only infantry can go get "healed" somewhere (vehicles get "repaired")
	if( obj->isKindOf( KINDOF_INFANTRY ) == FALSE )
		return FALSE;

	// infantry can only be healed at something that is designated as a heal pad
	if( healDest->isKindOf( KINDOF_HEAL_PAD ) == FALSE )
		return FALSE;

	// if the target is in the shroud, we can't do anything
	if( ownRulesOn() )
	{
		if( hasStatus( healDest, "NOT_IN_WORLD" ) || inFogFor( obj, healDest, commandSource ) || inOtherHive( obj, healDest ) )
			return FALSE;
	}
	else if (isShroudedForAction(obj, healDest, commandSource))
		return FALSE;

	BodyModuleInterface *body = obj->getBodyModule();
	if( body && body->getHealth() == body->getMaxHealth() )
	{
		//No point in healing if you have full health!
		return FALSE;
	}

	// all is well, we can be healed here
	return TRUE;

}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::canEnterObjectOld( const Object *obj, const Object *objectToEnter, CommandSourceType commandSource, CanEnterType mode )
{

	// sanity
	if( obj == nullptr || objectToEnter == nullptr )
		return FALSE;

	if( obj == objectToEnter )
	{
		//You can't contain yourself (crash fix for pow truck reselection)
		return FALSE;
	}

	// can't enter dead things
	if( objectToEnter->isEffectivelyDead() )
		return FALSE;

	const Bool ownRules = ownRulesOn();
	if( ownRules )
	{
		// (nothing about the fog: what the player can point at, he can send his units into)
		if( hasStatus( obj, "CARRYING_FLAG" ) || hasStatus( obj, "CLONED" ) ||
				hasStatus( objectToEnter, "DEPLOYED" ) || hasStatus( objectToEnter, "IN_STASIS" ) ||
				hasStatus( objectToEnter, "NOT_IN_WORLD" ) || hasStatus( objectToEnter, "UNPACKING" ) )
			return FALSE;
		if( hasKind( objectToEnter, "NO_FREEWILL_ENTER" ) )
			return FALSE;
		// (a man in the air: a parachutist, a rocket angel)
		if( obj->isKindOf( KINDOF_INFANTRY ) && hasStatus( obj, "AIRBORNE_TARGET" ) )
			return FALSE;
		if( isPlaceInOtherHive( obj, *objectToEnter->getPosition() ) )
			return FALSE;
		// (716480) a transport that is in something itself
		if( hasKind( objectToEnter, "TRANSPORT" ) && objectToEnter->getContainedBy() != nullptr )
			return FALSE;
	}
	// if the target is in the shroud, we can't do anything
	else if (isShroudedForAction(obj, objectToEnter, commandSource))
		return FALSE;

	// nothing can be done with things that are under construction
	if( obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) ||
			objectToEnter->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
	{
		return FALSE;
	}

	// Can't enter something being sold
	if( objectToEnter->testStatus(OBJECT_STATUS_SOLD) )
		return FALSE;
	if ( ( ( obj->isKindOf( KINDOF_IGNORED_IN_GUI ) ||  //As in, Angry Mob Members, Cargo Planes
		obj->isKindOf( KINDOF_MOB_NEXUS ) ) && !squadMayEnter( obj, objectToEnter ) ) ||
		objectToEnter->isKindOf( KINDOF_IGNORED_IN_GUI ) )  // As in Cargo Planes
	{

		return FALSE;
	}


  if (!ownRules && objectToEnter->isDisabledByType( DISABLED_SUBDUED ) && subduedShutsDoors())
    return FALSE; // a microwave tank has soldered the doors shut


	if( obj->isKindOf( KINDOF_STRUCTURE ) || obj->isKindOf( KINDOF_IMMOBILE ) )
	{
		//Structures or immobiles can't garrison
		return FALSE;
	}

	// Special case for unmanned vehicles. Any infantry unit can take over any unmanned vehicle!
	if( obj->isKindOf( KINDOF_INFANTRY ) && objectToEnter->isDisabledByType( DISABLED_UNMANNED ) )
	{
		if( ownRules ? !hasKind( obj, "CANNOT_HIJACK" ) : !obj->isKindOf( KINDOF_REJECT_UNMANNED ) )
		{
			//But only if it's allowed to.
			return TRUE;
		}
	}

	// Special case for aircraft.
	if( obj->isKindOf( KINDOF_AIRCRAFT ) && objectToEnter->isKindOf( KINDOF_FS_AIRFIELD ) )
	{
		if( obj->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) && obj->getCarrierDeckHeight() >= obj->getPosition()->z )
		{
			return FALSE;
		}

		if (!obj->isAboveTerrain())
			return FALSE;

		Bool parks = FALSE;
		if (judgesParking( obj, objectToEnter, parks ))
			return parks;

		if( obj->getControllingPlayer() == objectToEnter->getControllingPlayer() )
		{
			//Kris -- added code to prevent aircraft from landing in any airstrips other than their own!

			/// @todo srj -- this is horrible, but expedient.
			for (BehaviorModule** i = objectToEnter->getBehaviorModules(); *i; ++i)
			{
				ParkingPlaceBehaviorInterface* pp = (*i)->getParkingPlaceBehaviorInterface();
				if (pp == nullptr)
					continue;

				if (pp->hasReservedSpace(obj->getID()))
					return TRUE;

				if (pp->shouldReserveDoorWhenQueued(obj->getTemplate()) && pp->hasAvailableSpaceFor(obj->getTemplate()))
					return TRUE;
			}
		}
		return FALSE;
	}

	// first, see if we'd like to collide with 'other'
	for (BehaviorModule** m = obj->getBehaviorModules(); *m; ++m)
	{
		CollideModuleInterface* collide = (*m)->getCollide();
		if (!collide)
			continue;

		if( collide->wouldLikeToCollideWith( objectToEnter ) )
		{
			//I thought this was a little confusing that it would return TRUE here before
			//getting to any of the other checks. The key is that it usually doesn't return
			//TRUE because most things aren't trying to collide with objects. This is different
			//for terrorist converting carbombs, and pilots entering vehicles. In these cases,
			//the vehicles don't have transport capacities, therefore returning true here
			//foregoes that checking later on.
			return TRUE;
		}
	}

#ifdef ALLOW_SURRENDER
	if( objectToEnter->isKindOf( KINDOF_PRISON ) )
	{
		//We can't manually enter a prison!
		return FALSE;
	}
#endif

#ifdef ALLOW_SURRENDER
	if( objectToEnter->isKindOf( KINDOF_POW_TRUCK ) )
	{
		//We can't manually enter POWTruck, either!
		return FALSE;
	}
#endif

	// make sure our objectToEnter has a contain module.
	ContainModuleInterface *contain = objectToEnter->getContainFor(obj, mode == CHECK_CAPACITY);
	if( !contain )
	{
		return FALSE;
	}

	// only the container's own rules
	if( RA3OpenContain::canAlwaysEnter( contain, obj ) )
		return contain->isValidContainerFor( obj, FALSE );

	if( contain->isHealContain() && !( RA3HealContain::healContainOn() && dynamic_cast<const RA3HealContain *>(contain) != nullptr ) )
	{
		BodyModuleInterface *body = obj->getBodyModule();
		if( body->getHealth() == body->getMaxHealth() )
		{
			//This container is only used for the purposes of healing and we cannot
			//enter it with full health. This is not a normal container.
			return FALSE;
		}
	}

	if (mode == COMBATDROP_INTO)
	{
		// we don't care about valid container-ness, but we DO care about faction structures...
		// we aren't allowed to combat drop into them
		if (objectToEnter->isFactionStructure())
			return FALSE;
	}
	else
	{
		Bool checkCapacity = (mode == CHECK_CAPACITY);
		Int containCount = contain->getContainCount();
		Int stealthContainCount = contain->getStealthUnitsContained();
		Int nonStealthContainCount = containCount - stealthContainCount;

		// not ours... must do special checks.
		if (objectToEnter->getControllingPlayer() != obj->getControllingPlayer())
		{
			// not empty... can't do it.
			if (nonStealthContainCount > 0)
				return FALSE;

			// faction structure... can't do it.
			if (objectToEnter->isFactionStructure() && !entersFactionStructures(contain))
				return FALSE;

			// it's stealth-garrisoned... ignore check-cap and fall thru to
			// normal isValid test.
			if (stealthContainCount > 0 && nonStealthContainCount == 0)
				checkCapacity = FALSE;
		}

		// if our transport slot count is zero, we can't be transported. so punt.
		/// @todo srj -- seems like we should check always (not just for checkCap), but scared to change now -- check later
		// (716480: the player's order only, whatever the container's room; its template's TransportSlotCount, +580)
		if( ( ownRules ? commandSource == CMD_FROM_PLAYER : checkCapacity ) && obj->getTransportSlotCount() == 0 )
		{
			return FALSE;
		}

		// finally: make sure that objectToEnter is a valid container for obj
		if( contain->isValidContainerFor( obj, checkCapacity ) == FALSE )
		{
			return FALSE;
		}
	}

	return TRUE;

}

//-------------------------------------------------------------------------------------------------
CanAttackResult RA3ActionManager::getCanAttackObjectOld( const Object *obj, const Object *objectToAttack, CommandSourceType commandSource, AbleToAttackType attackType )
{
	// sanity
	if( !obj || !objectToAttack || obj->isEffectivelyDead() || objectToAttack->isEffectivelyDead() || objectToAttack == obj )
	{
		return ATTACKRESULT_NOT_POSSIBLE;
	}

	if( !obj->isAbleToAttack() )
	{
		return ATTACKRESULT_NOT_POSSIBLE;
	}

	CanAttackResult ownResult = ATTACKRESULT_NOT_POSSIBLE;
	if( ownRulesOn() )
	{
		// (a paralyzed one may still fight back by itself)
		if( obj->isDisabledByType( DISABLED_PARALYZED ) && commandSource == CMD_FROM_PLAYER )
			return ATTACKRESULT_NOT_POSSIBLE;
		if( hasStatus( objectToAttack, "NOT_IN_WORLD" ) || isPlaceInOtherHive( obj, *objectToAttack->getPosition() ) )
			return ATTACKRESULT_NOT_POSSIBLE;
	}
	if( judgesAttack( obj, objectToAttack, commandSource, attackType, ownResult ) )
		return ownResult;

	//has any weapons that are capable of inflicting damage. Special damage types are rejected
	//such as hack weapons... others can be added.
	CanAttackResult result = obj->getAbleToAttackSpecificObject( attackType, objectToAttack, commandSource );
	if( result != ATTACKRESULT_NOT_POSSIBLE  )
	{
		//Kris: August 5, 2003
		//Fix a case where the Demo_GLAInfantryWorker is able to attack using his passive bomb upgrade. We don't
		//want him to allow a visible attack cursor for the player. This code never checked for AutoChoosesSources
		//logic, but now we will but only when the commandSource is FROM_PLAYER.
		if( commandSource == CMD_FROM_PLAYER )
		{
			//Check if it's got any weapons that can be used.
			Bool anyValidWeapon = FALSE;
			for( Int i = 0; i < obj->getWeaponSlotCount();	i++ )
			{
				UnsignedInt cmdSourceMask = obj->getWeaponInWeaponSlotCommandSourceMask( (WeaponSlotType)i );
				if( cmdSourceMask )
				{
					anyValidWeapon = TRUE;
					break;
				}
			}
			if( !anyValidWeapon )
			{
				return ATTACKRESULT_NOT_POSSIBLE;
			}
		}

		if( result == ATTACKRESULT_INVALID_SHOT && obj->isKindOf( KINDOF_DOZER ) )
		{
			//For the case of dozers, we don't ever want to see an attack cursor
			//unless it's valid on a mine.
			const Weapon *weapon = obj->getCurrentWeapon();
			if( weapon && weapon->getDamageType() == DAMAGE_DISARM )
			{
				return ATTACKRESULT_NOT_POSSIBLE;
			}
		}
		return result;
	}

	//Special case code for stinger sites: Stinger sites have no weapons, instead -- their spawns are the weapons, in this case the
	//stinger soldiers.
	if( obj->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) )
	{
		//Look at the spawn behavior and evaluate them!
		SpawnBehaviorInterface *spawnInterface = obj->getSpawnBehaviorInterface();
		if( spawnInterface )
		{
			//We found the spawn interface, now get the closest slave to the target.
			Object *slave = spawnInterface->getClosestSlave( objectToAttack->getPosition() );

			if( slave )
			{
				result = slave->getAbleToAttackSpecificObject( attackType, objectToAttack, commandSource );
				if( result != ATTACKRESULT_NOT_POSSIBLE )
				{
					return result;
				}
			}
		}
    else if( result == ATTACKRESULT_NOT_POSSIBLE )// oh dear me. The weird case of a garrisoncontainer being a KINDOF_SPAWNS_ARE_THE_WEAPONS... the AmericaBuildingFirebase
    {
      ContainModuleInterface *contain = obj->getContain();
      if ( contain )
      {
        Object *rider = contain->getClosestRider( objectToAttack->getPosition() );
        if ( rider )
        {
          result = rider->getAbleToAttackSpecificObject( attackType, objectToAttack, commandSource );
          if( result != ATTACKRESULT_NOT_POSSIBLE )
            return result;
        }
      }
    }
	}

	return ATTACKRESULT_NOT_POSSIBLE;
}
