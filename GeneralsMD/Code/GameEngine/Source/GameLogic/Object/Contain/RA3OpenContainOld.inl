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

// RA3OpenContainOld.inl -- the end of RA3OpenContain.cpp: its functions as they were before their switches (CSE_RA3_CONTAIN_STEPS_OLD,
// CSE_RA3_CONTAIN_WHO_OLD, CSE_RA3_CONTAIN_TOUCH_OLD, CSE_RA3_CONTAIN_DEATH_OLD, CSE_RA3_CONTAIN_DOOR_OLD, CSE_RA3_PASSENGER_SEATS_OLD).
// Red Alert 3 and Uprising come here with a switch only. Command & Conquer 3 and Kane's Wrath, whose containers are built on this class and
// were not read in 1.9, still come here always: to be moved to CC3's classes when these go.

void RA3OpenContain::addOrRemoveObjFromWorldOld( Object *obj, Bool add )
{
	if ( TheGlobalData->m_ra3Only )
		RA3WeaponStatuses::setByEngine( obj, "NOT_IN_WORLD", !add );

	if ( obj->isKindOf( KINDOF_STRUCTURE ) )
		DEBUG_LOG( ( "WARNING: Containing/Removing structures like '%s' is potentially a very expensive and slow operation",
			obj->getTemplate()->getName().str() ) );

	if ( add )
	{
		ThePartitionManager->registerObject( obj );
		if ( obj->getDrawable() )
			obj->getDrawable()->setDrawableHidden( false );
		TheAI->pathfinder()->addObjectToPathfindMap( obj );
	}
	else
	{
		DEBUG_ASSERTCRASH( !getObject()->isEffectivelyDead() && !getObject()->isDestroyed(),
			( "object shouldn't become an occupant of a dead or destroyed container object" ) );
		obj->leaveGroup();
		ThePartitionManager->unRegisterObject( obj );
		if ( obj->getDrawable() )
			obj->getDrawable()->setDrawableHidden( isSlingRider( obj ) ? false : true );
		TheAI->pathfinder()->removeObjectFromPathfindMap( obj );
	}

	if ( obj->getContain() )
	{
		const ContainedItemsList *items = obj->getContain()->getContainedItemsList();
		if ( items )
		{
			for ( ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it )
			{
				if ( !obj->getContain()->isEnclosingContainerFor( *it ) )
					addOrRemoveObjFromWorldOld( *it, add );
			}
		}
	}
}

void RA3OpenContain::addToContainOld( Object *rider )
{
	if ( getObject()->checkAndDetonateBoobyTrap( rider ) )
	{
		if ( getObject()->isEffectivelyDead() || rider->isEffectivelyDead() )
			return;
	}

	if ( rider == nullptr )
		return;

	if ( rider->isDestroyed() )
	{
		DEBUG_CRASH( ( "'%s', which is destroyed, is about to be added to '%s'",
			rider->getTemplate()->getName().str(), getObject()->getTemplate()->getName().str() ) );
		return;
	}

	Drawable *riderDraw = rider->getDrawable();
	Bool wasSelected = ( riderDraw && riderDraw->isSelected() ) ? TRUE : FALSE;

	if ( rider->getContainedBy() != nullptr )
		return;

	addToContainList( rider );
	Object *us = getObject();
	const RA3OpenContainModuleData *kwData = getRA3OpenContainModuleData();
	CC3KWContainExtensions::onContainAddedModelConditions( us, kwData->m_kwModelConditionsNotEmpty );
	CC3KWContainExtensions::grantUpgradeContainerOnContain( us, kwData->m_kwUpgradeOnContain, getContainMax(), m_kwUpgradesGranted, rider );
	CC3KWContainExtensions::syncRiderContainedStatuses( us, rider, getStatusOfContained(), TRUE );
	m_playerEnteredMask = rider->getControllingPlayer()->getPlayerMask();

	if ( isEnclosingContainerFor( rider ) )
		addOrRemoveObjFromWorldOld( rider, false );

	redeployOccupants();

	onContaining( rider, wasSelected );

	rider->onContainedBy( getObject() );
	doLoadSound();
}

void RA3OpenContain::removeFromContainOld( Object *rider, Bool exposeStealthUnits )
{
	if ( rider == nullptr )
		return;

	Object *containedBy = rider->getContainedBy();
	if ( containedBy != getObject() )
		return;

	if ( m_containList.empty() )
		return;

	ContainedItemsList::iterator it = std::find( m_containList.begin(), m_containList.end(), rider );
	if ( it != m_containList.end() )
		removeFromContainViaIteratorOld( it, exposeStealthUnits );
}

void RA3OpenContain::removeFromContainViaIteratorOld( ContainedItemsList::iterator it, Bool exposeStealthUnits )
{
	Object *rider = *it;

	m_containList.erase( it );
	m_containListSize--;
	Object *us = getObject();
	const RA3OpenContainModuleData *kwData = getRA3OpenContainModuleData();
	CC3KWContainExtensions::syncRiderContainedStatuses( us, rider, getStatusOfContained(), FALSE );
	CC3KWContainExtensions::onContainRemovedModelConditions( us, getContainCount(), kwData->m_kwModelConditionsNotEmpty );
	if ( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
	{
		m_stealthUnitsContained--;
		if ( exposeStealthUnits )
		{
			if ( CC3Stealth::has( rider ) )
				CC3Stealth::markAsDetected( rider );
			else
				RA3WeaponStatuses::markFieldInvisibilityDetected( rider, 0 );
		}
	}

	if ( isEnclosingContainerFor( rider ) )
	{
		addOrRemoveObjFromWorldOld( rider, true );
		rider->setPosition( getObject()->getPosition() );
	}

	rider->setLayer( getObject()->getLayer() );
	doUnloadSound();

	onRemoving( rider );
	rider->onRemovedFrom( getObject() );
}

void RA3OpenContain::passengersChangedOld( Object *rider, Bool entered )
{
	if ( !TheGlobalData->m_ra3Only )
		return;
	Object *us = getObject();
	const std::vector<AsciiString> &whileContaining = getRA3OpenContainModuleData()->m_statusWhileContaining;
	if ( whileContaining.empty() || !RA3WeaponStatuses::engineStatuses() )
		RA3WeaponStatuses::set( us, "CONTAINER_OCCUPIED", getContainCount() > 0 );
	else
		for ( const AsciiString &st : whileContaining )
			RA3WeaponStatuses::set( us, st.str(), getContainCount() > 0 );
	if ( !rider )
		return;
	if ( isGarrisonable() )
		RA3WeaponStatuses::setByEngine( rider, "INSIDE_GARRISON", entered );
	RA3SecondaryObjectListenerModule::notifyPassengerChanged( us, rider, entered, m_containList );
	for ( const RA3OpenContainModuleData::PassengerUpgrade &pu : getRA3OpenContainModuleData()->m_passengerUpgrades )
	{
		if ( !pu.filter.matches( rider, us ) || !TheRA3UpgradeCenter )
			continue;
		const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade( pu.upgrade );
		if ( !u )
			continue;
		if ( entered )
		{
			if ( !RA3ObjectExtension::hasUpgrade(us, u ) )
				RA3ObjectExtension::giveUpgrade(us, u );
			continue;
		}
		Bool still = FALSE;
		for ( ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it )
			if ( *it != rider && pu.filter.matches( *it, us ) )
				still = TRUE;
		if ( !still && RA3ObjectExtension::hasUpgrade(us, u ) )
			RA3ObjectExtension::removeUpgrade(us, u );
	}
}

void RA3OpenContain::onCollideOld( Object *other )
{
	const char *contestOld = CSE_LOGIC_ENV( "CSE_RA3_CONTEST_GARRISON_OLD" );
	const Bool ra3StealthEvictOnly = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( contestOld && contestOld[0] == '1' );
	for ( ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
	{
		Object *rider = *it;
		++it;

		if ( rider->getControllingPlayer() != other->getControllingPlayer() &&
			( !ra3StealthEvictOnly || rider->isKindOf( KINDOF_STEALTH_GARRISON ) ) )
		{
			if ( rider->getAI() )
			{
				if ( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
					CC3Stealth::markAsDetected( rider );
				rider->getAI()->aiExit( getObject(), CMD_FROM_AI );
			}
			else
			{
				removeFromContain( rider, TRUE );
			}
		}
	}

	if ( !isValidContainerFor( other, TRUE ) )
		return;

	const Bool heliBoardOld = ( CSE_LOGIC_ENV( "CSE_RA3_TWINBLADE_TRANSPORT_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_TWINBLADE_TRANSPORT_OLD" )[0] == '1' ) ||
		( CSE_LOGIC_ENV( "CSE_RA3_HELI_TRANSPORT_BOARD_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_HELI_TRANSPORT_BOARD_OLD" )[0] == '1' );
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	if ( !heliBoardOld && !takesWhileFlying() && !RA3JetAIUpdate::ra3TakesBoarders( getObject() ) && RA3Pathfinder::ra3Rules4Game() && getObject()->isKindOf( KINDOF_AIRCRAFT ) &&
		!( parked >= 0 && RA3WeaponStatuses::isOn( getObject(), parked ) ) &&
		( getObject()->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) || getObject()->isSignificantlyAboveTerrain() ) )
		return;

	addToContain( other );
}

void RA3OpenContain::throwOutAndKillOld()
{
	std::vector<ObjectID> ids;
	for ( const Object *rider : m_containList )
		if ( rider != nullptr )
			ids.push_back( rider->getID() );
	for ( ObjectID id : ids )
	{
		Object *rider = TheGameLogic->findObjectByID( id );
		if ( rider == nullptr || rider->getContainedBy() != getObject() )
			continue;
		const Coord3D was = *rider->getPosition();
		removeFromContain( rider, FALSE );
		RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( rider );
		if ( physics != nullptr && RA3PhysicsBehavior::ra3Ballistic( rider ) )
		{
			if ( isGarrisonable() )
				rider->setPosition( &was );
			const Vector3 front = rider->getTransformMatrix()->Get_X_Vector();
			const Real speed = GameLogicRandomValueReal( 2.5f, 5.0f );
			Coord3D v;
			v.x = front.X * speed;
			v.y = front.Y * speed;
			v.z = speed;
			if ( isGarrisonable() )
			{
				physics->setStunned( TRUE );
				if ( physics->getIsStunned() )
					rider->setModelConditionState( MODELCONDITION_STUNNED_FLAILING );
			}
			physics->ra3LaunchWithVelocity( v, nullptr, nullptr, FALSE );
		}
		if ( !rider->isEffectivelyDead() )
			rider->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
	}
}

void RA3OpenContain::onDieOld()
{
	if ( getRA3OpenContainModuleData()->m_killPassengersOnDeath && RA3PhysicsBehavior::ra3NewUpdate() )
		throwOutAndKillOld();
	else if ( getRA3OpenContainModuleData()->m_damagePercentageToUnits > 0.0f )
		processDamageToContainedOld( getRA3OpenContainModuleData()->m_damagePercentageToUnits );

	killRidersWhoAreNotFreeToExit( INVALID_ID );

	removeAllContained();
}

void RA3OpenContain::processDamageToContainedOld( Real percentDamage )
{
	const DeathType deathType = getRA3OpenContainModuleData()->m_isBurnedDeathToUnits ? DEATH_BURNED : DEATH_NORMAL;
	const std::vector<Object *> containCopy( m_containList.begin(), m_containList.end() );
	for ( Object *object : containCopy )
	{
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = deathType;
		damageInfo.in.m_sourceID = getObject()->getID();
		damageInfo.in.m_amount = object->getBodyModule()->getMaxHealth() * percentDamage;
		object->attemptDamage( &damageInfo );
		if ( !object->isEffectivelyDead() && percentDamage == 1.0f )
			object->kill();
	}
}

static Bool ra3GarrisonParkedBarsForContain( const Object *us )
{
	if ( !RA3GameObjectTemplate::of(us->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED ) )
		return FALSE;
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_GARRISON_PARKED_OLD" );
	if ( !RA3Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) )
		return FALSE;
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	return !( parked >= 0 && RA3WeaponStatuses::isOn( us, parked ) );
}

Bool RA3OpenContain::isSlingRider( const Object *obj ) const
{
	if ( obj == nullptr || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_TWINBLADE_VEHICLE_OLD" );
	if ( old != nullptr && old[0] == '1' )
		return FALSE;
	const RA3OpenContainModuleData *modData = getRA3OpenContainModuleData();
	return modData->m_slingBone.isNotEmpty() && modData->m_slingFilter.isSet() &&
		modData->m_slingFilter.matches( obj, getObject() );
}

Bool RA3OpenContain::isValidContainerForOld( const Object *obj, Bool checkCapacity ) const
{
	const Object *us = getObject();
	const RA3OpenContainModuleData *modData = getRA3OpenContainModuleData();
	const char *twinVehOld = CSE_LOGIC_ENV( "CSE_RA3_TWINBLADE_VEHICLE_OLD" );
	const Bool ra3FilterOverridesAllowKind = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!( twinVehOld != nullptr && twinVehOld[0] == '1' ) && modData->m_passengerFilter.isSet();

	if ( ( !ra3FilterOverridesAllowKind && obj->isAnyKindOf( modData->m_allowInsideKindOf ) == FALSE ) ||
		obj->isAnyKindOf( modData->m_forbidInsideKindOf ) == TRUE )
		return false;

	if ( modData->m_passengerFilter.isSet() && !modData->m_passengerFilter.matches( obj, us ) )
		return false;

	if ( checkCapacity && isSlingRider( obj ) && modData->m_slingMax > 0 )
	{
		Int slungCount = 0;
		for ( ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it )
			if ( *it != obj && isSlingRider( *it ) )
				++slungCount;
		if ( slungCount >= modData->m_slingMax )
			return false;
	}

	if ( ra3GarrisonParkedBarsForContain( us ) )
		return false;

	Bool relationshipRestricted = FALSE;
	Relationship r = obj->getRelationship( us );
	switch ( r )
	{
		case ALLIES:
			if ( modData->m_allowAlliesInside == FALSE )
				relationshipRestricted = TRUE;
			break;
		case ENEMIES:
			if ( modData->m_allowEnemiesInside == FALSE )
				relationshipRestricted = TRUE;
			break;
		case NEUTRAL:
			if ( modData->m_allowNeutralInside == FALSE )
				relationshipRestricted = TRUE;
			break;
		default:
			return FALSE;
	}

	if ( relationshipRestricted == TRUE &&
		!( modData->m_allowOwnPlayerInside && obj->getControllingPlayer() == us->getControllingPlayer() ) )
		return FALSE;

	return true;
}

void RA3OpenContain::exitObjectViaDoorOld( Object *exitObj )
{
	removeFromContain( exitObj );
	Object *me = getObject();

	m_doorCloseCountdown = getRA3OpenContainModuleData()->m_doorOpenTime;
	if ( m_doorCloseCountdown )
		me->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_CLOSING, MODELCONDITION_DOOR_1_OPENING );

	Int numberExits = getRA3OpenContainModuleData()->m_numberOfExitPaths;
	if ( numberExits > 0 )
	{
		AsciiString startBone( "ExitStart" );
		AsciiString endBone( "ExitEnd" );
		Coord3D startPosition;
		Coord3D endPosition;
		if ( numberExits > 1 )
		{
			char suffix[8];
			itoa( m_whichExitPath, suffix, 10 );
			if ( m_whichExitPath < 10 )
			{
				startBone.concat( '0' );
				endBone.concat( '0' );
			}
			m_whichExitPath = ( m_whichExitPath % numberExits ) + 1;
			startBone.concat( suffix );
			endBone.concat( suffix );
		}
		me->getSingleLogicalBonePosition( startBone.str(), &startPosition, nullptr );
		me->getSingleLogicalBonePosition( endBone.str(), &endPosition, nullptr );

		Real exitAngle = me->getOrientation();
		PhysicsBehavior *physics = exitObj->getPhysics();
		Bool canFall = physics ? physics->getAllowToFall() : false;
		exitObj->setPosition( &startPosition );
		exitObj->setOrientation( exitAngle );
		exitObj->setLayer( me->getLayer() );

		AIUpdateInterface *ai = exitObj->getAI();
		AIUpdateInterface *myAi = me->getAI();
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		if ( ai )
		{
			if ( myAi && myAi->isIdle() && me->isKindOf( KINDOF_VEHICLE ) )
			{
				TheAI->pathfinder()->removeUnitFromPathfindMap( me );
				TheAI->pathfinder()->updatePos( me, me->getPosition() );
				TheAI->pathfinder()->updateGoal( me, me->getPosition(), TheTerrainLogic->getLayerForDestination( me->getPosition() ) );
			}
			ai->ignoreObstacle( nullptr );
			ai->setIgnoreCollisionTime( LOGICFRAMES_PER_SECOND );
			RA3Pathfinder::get()->adjustExitPoint( exitObj, ai->getPathfindLocoProps(), &endPosition );
		}
		std::vector<Coord3D> exitPath;
		exitPath.push_back( endPosition );
		exitPath.push_back( endPosition );
		if ( const Coord3D *rallyPoint = getRallyPoint() )
			exitPath.push_back( *rallyPoint );

		if ( ai )
		{
			if ( physics )
				physics->setAllowToFall( false );
			ai->aiFollowPath( &exitPath, me, CMD_FROM_AI );
			TheAI->pathfinder()->updateGoal( exitObj, &endPosition, TheTerrainLogic->getLayerForDestination( &endPosition ) );
		}
		if ( physics )
			physics->setAllowToFall( canFall );
	}
	else
	{
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	}
}

void RA3OpenContain::exitObjectInAHurryOld( Object *exitObj )
{
	removeFromContain( exitObj );
	Object *me = getObject();

	m_doorCloseCountdown = getRA3OpenContainModuleData()->m_doorOpenTime;
	if ( m_doorCloseCountdown )
		me->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_CLOSING, MODELCONDITION_DOOR_1_OPENING );

	Int numberExits = getRA3OpenContainModuleData()->m_numberOfExitPaths;
	if ( numberExits > 0 )
	{
		AsciiString startBone( "ExitStart" );
		AsciiString endBone( "ExitEnd" );
		Coord3D startPosition;
		Coord3D endPosition;
		if ( numberExits > 1 )
		{
			char suffix[8];
			itoa( m_whichExitPath, suffix, 10 );
			if ( m_whichExitPath < 10 )
			{
				startBone.concat( '0' );
				endBone.concat( '0' );
			}
			m_whichExitPath = ( m_whichExitPath % numberExits ) + 1;
			startBone.concat( suffix );
			endBone.concat( suffix );
		}
		me->getSingleLogicalBonePosition( startBone.str(), &startPosition, nullptr );
		me->getSingleLogicalBonePosition( endBone.str(), &endPosition, nullptr );

		Real exitAngle = me->getOrientation();
		exitObj->setPosition( &startPosition );
		exitObj->setOrientation( exitAngle );
		exitObj->setLayer( me->getLayer() );

		std::vector<Coord3D> exitPath;
		exitPath.push_back( endPosition );
		AIUpdateInterface *ai = exitObj->getAI();
		AIUpdateInterface *myAi = me->getAI();
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		if ( ai )
		{
			if ( myAi && myAi->isIdle() && me->isKindOf( KINDOF_VEHICLE ) )
			{
				TheAI->pathfinder()->removeUnitFromPathfindMap( me );
				TheAI->pathfinder()->updatePos( me, me->getPosition() );
				TheAI->pathfinder()->updateGoal( me, me->getPosition(), TheTerrainLogic->getLayerForDestination( me->getPosition() ) );
			}
			ai->ignoreObstacle( nullptr );
			ai->setIgnoreCollisionTime( LOGICFRAMES_PER_SECOND );
			RA3Pathfinder::get()->adjustExitPoint( exitObj, ai->getPathfindLocoProps(), &endPosition );
		}
		exitPath.push_back( endPosition );
		if ( m_rallyPointExists )
			exitPath.push_back( m_rallyPoint );

		if ( ai )
		{
			ai->doQuickExit( &exitPath );
			TheAI->pathfinder()->updateGoal( exitObj, &endPosition, TheTerrainLogic->getLayerForDestination( &endPosition ) );
		}
	}
	else
	{
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	}
}

void RA3OpenContain::redeployOccupantsOld()
{
	m_noFirePointsInArt = false;
	m_firePointStart = -1;
	m_firePointNext = 0;
	m_firePointSize = 0;

	for ( ContainedItemsList::const_reverse_iterator it = getContainList().rbegin(); it != getContainList().rend(); ++it )
		putObjAtNextFirePointOld( *it );
}

void RA3OpenContain::putObjAtNextFirePointOld( Object *obj )
{
	if ( obj != nullptr && isSlingRider( obj ) )
	{
		const RA3OpenContainModuleData *modData = getRA3OpenContainModuleData();
		Coord3D bonePos = *getObject()->getPosition();
		Matrix3D boneMtx = *getObject()->getTransformMatrix();
		if ( !getObject()->getSingleLogicalBonePosition( modData->m_slingBone.str(), &bonePos, &boneMtx ) )
		{
			AsciiString numbered( modData->m_slingBone );
			numbered.concat( "01" );
			getObject()->getSingleLogicalBonePosition( numbered.str(), &bonePos, &boneMtx );
		}
		obj->setTransformMatrix( &boneMtx );
		if ( Drawable *d = obj->getDrawable() )
			d->setDrawableHidden( false );
		return;
	}

	if ( m_firePointSize == 0 && m_noFirePointsInArt == false )
	{
		m_firePointSize = getObject()->getMultiLogicalBonePosition(
			getRA3OpenContainModuleData()->m_firePointBone.str(), MAX_FIRE_POINTS, nullptr, m_firePoints, TRUE );
		if ( m_firePointSize == 0 )
			m_noFirePointsInArt = TRUE;
	}

	if ( m_noFirePointsInArt == TRUE )
	{
		obj->setPosition( getObject()->getPosition() );
		return;
	}

	Matrix3D matrix;
	if ( getRA3OpenContainModuleData()->m_passengersInTurret )
	{
		AsciiString firepoint( getRA3OpenContainModuleData()->m_firePointBone );
		char suffix[8];
		itoa( m_firePointNext + 1, suffix, 10 );
		if ( m_firePointNext < 10 )
			firepoint.concat( '0' );
		firepoint.concat( suffix );
		getObject()->getSingleLogicalBonePositionOnTurret( TURRET_MAIN, firepoint.str(), nullptr, &matrix );
	}
	else
	{
		matrix = m_firePoints[m_firePointNext];
	}

	Vector3 vectorPos = matrix.Get_Translation();
	Coord3D pos;
	pos.set( vectorPos.X, vectorPos.Y, vectorPos.Z );

	if ( isEnclosingContainerFor( obj ) )
		obj->setPosition( &pos );
	else
		obj->setTransformMatrix( &matrix );

	m_firePointNext++;
	if ( m_firePointNext >= m_firePointSize )
		m_firePointNext = 0;
}

void RA3OpenContain::scatterToNearbyPositionOld( Object *rider )
{
	Object *theContainer = getObject();
	Real angle = GameLogicRandomValueReal( 0.0f, 2.0f * PI );
	Real minRadius = theContainer->getGeometryInfo().getBoundingCircleRadius();
	Real maxRadius = minRadius + minRadius / 2.0f;
	const Coord3D *containerPos = theContainer->getPosition();
	Real dist = GameLogicRandomValueReal( minRadius, maxRadius );

	Coord3D pos;
	pos.x = dist * Cos( angle ) + containerPos->x;
	pos.y = dist * Sin( angle ) + containerPos->y;
	pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, theContainer->getLayer() );

	rider->setOrientation( angle );

	AIUpdateInterface *ai = rider->getAI();
	if ( ai )
	{
		rider->setPosition( theContainer->getPosition() );
		ai->ignoreObstacle( theContainer );
		ai->aiMoveToPosition( &pos, CMD_FROM_AI );
	}
	else
	{
		rider->setPosition( &pos );
	}
}

Real RA3OpenContain::getContainedItemsMass() const
{
	Real mass = 0.0f;
	for ( ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it )
	{
		PhysicsBehavior *phys = ( *it )->getPhysics();
		if ( phys )
			mass += phys->getMass();
	}
	return mass;
}
