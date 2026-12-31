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

// RA3ParkingPlaceBehaviorOld.inl -- the airfield as Zero Hour keeps it: Command & Conquer 3's and Kane's Wrath's, and Red Alert 3's with
// CSE_RA3_PARKING_PLACE_OLD=1

#define RA3_HEAL_RATE_FRAMES ((Int)(LOGICFRAMES_PER_SECOND / 5))

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::hasEmptySpaceOld() const
{
	if ( !m_gotInfo )
		return FALSE;
	for ( std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		ObjectID id = it->m_objectInSpace;
		if ( id != INVALID_ID )
		{
			Object *obj = TheGameLogic->findObjectByID( id );
			if ( obj == nullptr || obj->isEffectivelyDead() )
				id = INVALID_ID;
		}
		if ( id == INVALID_ID && it->m_reservedForExit == false )
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::canParkObjectOld( const Object *jet ) const
{
	if ( jet == nullptr || !m_gotInfo )
		return FALSE;
	if ( RA3WeaponStatuses::isOn( jet, "CLONED" ) )
		return FALSE;
	if ( !shouldReserveDoorWhenQueued( jet->getTemplate() ) )
		return FALSE;
	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	if ( d->m_canParkFilter.isSet() && !d->m_canParkFilter.matches( jet, getObject() ) )
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::buildInfoOld()
{
	if ( m_gotInfo )
		return;

	if ( getObject()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) ||
		getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		return;

	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	ProductionUpdateInterface *pu = getObject()->getProductionUpdateInterface();

	m_spaces.reserve( d->m_numRows * d->m_numCols );

	Int door = 0;
	{
		ParkingPlaceInfo info;
		for ( Int row = 0; row < d->m_numRows; ++row )
		{
			for ( Int col = 0; col < d->m_numCols; ++col )
			{
				AsciiString tmp;
				Matrix3D mtx;

				if ( d->m_bones )
				{
					tmp.format( "Runway%dPark%dHan", col, row );
					getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_hangarStart, &mtx );
					info.m_hangarStartOrient = mtx.Get_Z_Rotation();
					info.m_location = info.m_hangarStart;
					info.m_orientation = info.m_hangarStartOrient;
					info.m_prep = info.m_hangarStart;
					info.m_runway = col;
					info.m_door = (ExitDoorType)door++;
					info.m_objectInSpace = INVALID_ID;
					info.m_reservedForExit = false;
					if ( pu )
						pu->setHoldDoorOpen( info.m_door, false );
					m_spaces.push_back( info );
					continue;
				}

				tmp.format( "Runway%dPark%dHan", col + 1, row + 1 );
				getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_hangarStart, &mtx );
				info.m_hangarStartOrient = mtx.Get_Z_Rotation();

				tmp.format( "Runway%dParking%d", col + 1, row + 1 );
				getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_location, &mtx );
				info.m_orientation = mtx.Get_Z_Rotation();

				tmp.format( "Runway%dPrep%d", col + 1, row + 1 );
				getObject()->getSingleLogicalBonePosition( tmp.str(), &info.m_prep, nullptr );

				info.m_runway = col;
				info.m_door = (ExitDoorType)door++;
				info.m_objectInSpace = INVALID_ID;
				info.m_reservedForExit = false;
				if ( pu )
					pu->setHoldDoorOpen( info.m_door, false );

				m_spaces.push_back( info );
			}
		}
	}

	m_gotInfo = true;
	if ( d->m_bones && parkingDoorsFilterOn() )
	{
		const Int hangarCount = std::min( (Int)m_spaces.size(), 4 );
		for ( Int doorIdx = 0; doorIdx <= hangarCount; ++doorIdx )
		{
			const Int tblDoor = doorIdx < hangarCount ? doorIdx : 4;
			if ( d->m_doorsUnpackOpen )
			{
				transitionDoor( tblDoor, FALSE );
			}
			else
			{
				ra3ClearDoorFlags( getObject(), tblDoor );
				getObject()->setModelConditionState( kRA3ParkingDoorFlags[tblDoor][3] );
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::purgeDeadOld()
{
	buildInfo();

	ProductionUpdateInterface *pu = getObject()->getProductionUpdateInterface();
	{
		for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
		{
			if ( it->m_objectInSpace != INVALID_ID )
			{
				Object *obj = TheGameLogic->findObjectByID( it->m_objectInSpace );
				if ( obj == nullptr || obj->isEffectivelyDead() )
				{
					it->m_objectInSpace = INVALID_ID;
					it->m_reservedForExit = false;
					it->m_postponedRunwayReservationForTakeoff = false;
					if ( pu )
						pu->setHoldDoorOpen( it->m_door, false );
					if ( getRA3ParkingPlaceBehaviorModuleData()->m_bones && parkingDoorsFilterOn() )
						transitionDoor( (Int)it->m_door, FALSE );
				}
			}
		}
	}

	{
		Bool anythingPurged = false;
		for ( std::list<HealingInfo>::iterator it = m_healing.begin(); it != m_healing.end(); )
		{
			if ( it->m_gettingHealedID != INVALID_ID )
			{
				Object *objToHeal = TheGameLogic->findObjectByID( it->m_gettingHealedID );
				if ( objToHeal == nullptr || objToHeal->isEffectivelyDead() )
				{
					it = m_healing.erase( it );
					anythingPurged = true;
				}
				else
				{
					++it;
				}
			}
		}
		if ( anythingPurged )
			resetWakeFrame();
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::hasReservedSpaceOld( ObjectID id ) const
{
	if ( !m_gotInfo )
		return false;

	if ( id == INVALID_ID )
		return false;

	for ( std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace == id )
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Int RA3ParkingPlaceBehavior::getSpaceIndexOld( ObjectID id ) const
{
	if ( id == INVALID_ID )
		return -1;

	Int index = 0;
	for ( std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); it++, index++ )
	{
		if ( it->m_objectInSpace == id )
			return index;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
RA3ParkingPlaceBehavior::ParkingPlaceInfo *RA3ParkingPlaceBehavior::findPPI( ObjectID id )
{
	DEBUG_ASSERTCRASH( id != INVALID_ID, ( "call findEmptyPPI instead" ) );

	if ( !m_gotInfo || id == INVALID_ID )
		return nullptr;

	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace == id )
			return &( *it );
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3ParkingPlaceBehavior::ParkingPlaceInfo *RA3ParkingPlaceBehavior::findEmptyPPI()
{
	if ( !m_gotInfo )
		return nullptr;

	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace == INVALID_ID && it->m_reservedForExit == false )
			return &( *it );
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::hasAvailableSpaceForOld( const ThingTemplate *thing ) const
{
	if ( !m_gotInfo )
		return false;

	if ( thing->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		return true;

	if ( parkingDoorsFilterOn() )
	{
		const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
		if ( d->m_canParkFilter.isSet() &&
			!d->m_canParkFilter.matchesTemplate( thing, getObject()->getControllingPlayer(), getObject() ) )
			return false;
	}

	return hasEmptySpace();
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::padNowOld( ObjectID id, Coord3D *pos, Real *orient ) const
{
	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
	const Int index = getSpaceIndex( id );
	if ( !d->m_bones || index < 0 || d->m_numCols <= 0 )
		return FALSE;
	AsciiString bone;
	bone.format( "Runway%dPark%dHan", index % d->m_numCols, index / d->m_numCols );
	Matrix3D mtx;
	getObject()->getSingleLogicalBonePosition( bone.str(), pos, &mtx );
	*orient = mtx.Get_Z_Rotation();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::reserveSpaceOld( ObjectID id, Real parkingOffset, ParkingPlaceBehaviorInterface::PPInfo *info )
{
	if ( rauGunshipFsmOn() )
	{
		const Object *candidate = TheGameLogic->findObjectByID( id );
		if ( candidate && RA3GameObjectTemplate::of(candidate->getTemplate()).hasKindOfBit( 300 ) )
			return false;
	}
	buildInfo();
	purgeDead();
	if ( parkingDoorsFilterOn() && id != INVALID_ID )
	{
		const Object *candidate = TheGameLogic->findObjectByID( id );
		if ( candidate && !canParkObject( candidate ) )
			return false;
	}

	const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();

	ParkingPlaceInfo *ppi = findPPI( id );
	if ( ppi == nullptr )
	{
		ppi = findEmptyPPI();
		if ( ppi == nullptr )
		{
			DEBUG_CRASH( ( "No parking places!" ) );
			return false;
		}
	}

	ppi->m_objectInSpace = id;
	ppi->m_reservedForExit = false;

	if ( d->m_landingDeckHeightOffset )
	{
		Object *obj = TheGameLogic->findObjectByID( id );
		if ( obj )
		{
			obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) );
		}
	}

	if ( info )
	{
		calcPPInfo( id, info );
		if ( parkingOffset != 0.0f )
		{
			info->parkingSpace.x += parkingOffset * Cos( ppi->m_orientation );
			info->parkingSpace.y += parkingOffset * Sin( ppi->m_orientation );
		}
	}

	ProductionUpdateInterface *pu = getObject()->getProductionUpdateInterface();
	if ( pu )
		pu->setHoldDoorOpen( ppi->m_door, true );
	if ( d->m_bones && parkingDoorsFilterOn() )
		transitionDoor( (Int)ppi->m_door, TRUE );

	return true;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::calcPPInfoOld( ObjectID id, PPInfo *info )
{
	ParkingPlaceInfo *ppi = findPPI( id );
	if ( !ppi )
		return;

	if ( info )
	{
		const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
		info->parkingSpace = d->m_parkInHangars ? ppi->m_hangarStart : ppi->m_location;
		info->runwayPrep = ppi->m_prep;
		info->parkingOrientation = d->m_parkInHangars ? ppi->m_hangarStartOrient : ppi->m_orientation;
		info->runwayStart = ppi->m_hangarStart;		// (no runway: up and down over the hangar)
		info->runwayEnd = ppi->m_hangarStart;
		info->runwayApproach = ppi->m_hangarStart;
		info->runwayApproach.z += d->m_approachHeight + d->m_landingDeckHeightOffset;
		info->runwayExit = info->runwayApproach;
		info->hangarInternal = ppi->m_hangarStart;
		info->hangarInternalOrient = ppi->m_hangarStartOrient;
		info->runwayTakeoffDist = 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::releaseSpaceOld( ObjectID id )
{
	buildInfo();
	purgeDead();

	ProductionUpdateInterface *pu = getObject()->getProductionUpdateInterface();
	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace == id )
		{
			it->m_objectInSpace = INVALID_ID;
			it->m_reservedForExit = false;
			it->m_postponedRunwayReservationForTakeoff = false;
			if ( pu )
				pu->setHoldDoorOpen( it->m_door, false );
			if ( getRA3ParkingPlaceBehaviorModuleData()->m_bones && parkingDoorsFilterOn() )
				transitionDoor( (Int)it->m_door, FALSE );
			break;
		}
	}

	Object *obj = TheGameLogic->findObjectByID( id );
	if ( obj )
	{
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::resetWakeFrame()
{
	if ( m_healing.empty() )
	{
		m_nextHealFrame = FOREVER;
	}
	else
	{
		m_nextHealFrame = TheGameLogic->getFrame() + RA3_HEAL_RATE_FRAMES;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::setHealeeOld( Object *healee, Bool add )
{
	if ( add )
	{
		for ( std::list<HealingInfo>::const_iterator it = m_healing.begin(); it != m_healing.end(); ++it )
		{
			if ( it->m_gettingHealedID == healee->getID() )
				return;
		}
		HealingInfo info;
		info.m_gettingHealedID = healee->getID();
		info.m_healStartFrame = TheGameLogic->getFrame();
		m_healing.push_back( info );
		resetWakeFrame();
	}
	else
	{
		for ( std::list<HealingInfo>::iterator it = m_healing.begin(); it != m_healing.end(); )
		{
			if ( it->m_gettingHealedID == healee->getID() )
			{
				it = m_healing.erase( it );
				resetWakeFrame();
			}
			else
			{
				++it;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::defectAllParkedUnitsOld( Team *newTeam, UnsignedInt detectionTime )
{
	buildInfo();
	purgeDead();

	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace != INVALID_ID )
		{
			Object *obj = TheGameLogic->findObjectByID( it->m_objectInSpace );
			if ( obj == nullptr || obj->isEffectivelyDead() )
				continue;

			RA3JetAIUpdate *ju = jetAIOf( obj );
			Bool takeoffOrLanding = ju ? ju->friend_isTakeoffOrLandingInProgress() : false;

			if ( obj->isAboveTerrain() && !takeoffOrLanding )
			{
				if ( newTeam->getControllingPlayer() != obj->getControllingPlayer() )
				{
					releaseSpace( obj->getID() );
					if ( obj->getProducerID() == getObject()->getID() )
						obj->setProducer( nullptr );
				}
			}
			else
			{
				obj->defect( newTeam, detectionTime );
			}
		}
	}

	purgeDead();
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::killAllParkedUnitsOld()
{
	buildInfo();
	purgeDead();

	for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		if ( it->m_objectInSpace != INVALID_ID )
		{
			Object *obj = TheGameLogic->findObjectByID( it->m_objectInSpace );
			if ( obj == nullptr || obj->isEffectivelyDead() )
				continue;

			RA3JetAIUpdate *ju = jetAIOf( obj );
			Bool takeoffOrLanding = ju ? ju->friend_isTakeoffOrLandingInProgress() : false;

			if ( obj->isAboveTerrain() && !takeoffOrLanding )
				continue;

			obj->kill();
		}
	}

	purgeDead();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ParkingPlaceBehavior::updateOld()
{
	buildInfo();
	purgeDead();
	if ( !m_landingQueue.empty() && RA3JetAIUpdate::ra3LandingQueueOn() )
		serveLandingQueue();

	UnsignedInt now = TheGameLogic->getFrame();
	if ( now >= m_nextHealFrame )
	{
		m_nextHealFrame = now + RA3_HEAL_RATE_FRAMES;
		const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
		for ( std::list<HealingInfo>::iterator it = m_healing.begin(); it != m_healing.end(); )
		{
			if ( it->m_gettingHealedID != INVALID_ID )
			{
				Object *objToHeal = TheGameLogic->findObjectByID( it->m_gettingHealedID );
				if ( objToHeal == nullptr || objToHeal->isEffectivelyDead() )
				{
					it = m_healing.erase( it );
				}
				else
				{
					DamageInfo healInfo;
					healInfo.in.m_damageType = DAMAGE_HEALING;
					healInfo.in.m_deathType = DEATH_NONE;
					healInfo.in.m_sourceID = getObject()->getID();
					healInfo.in.m_amount = RA3_HEAL_RATE_FRAMES * d->m_healAmount * SECONDS_PER_LOGICFRAME_REAL;

					BodyModuleInterface *body = objToHeal->getBodyModule();
					body->attemptHealing( &healInfo );
					++it;
				}
			}
		}
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ParkingPlaceBehavior::requestLandingOld( Object *jet, Real parkingOffset, Coord3D *point )
{
	if ( parkingDoorsFilterOn() )
	{
		buildInfo();
		if ( !canParkObject( jet ) )
			return FALSE;
	}
	const ObjectID id = jet->getID();
	if ( ( m_landingQueue.empty() && ( parkingDoorsFilterOn() ? hasEmptySpace() : hasAvailableSpaceFor( jet->getTemplate() ) ) ) || hasReservedSpace( id ) )
	{
		PPInfo info;
		*point = *getObject()->getPosition();
		if ( reserveSpace( id, parkingOffset, &info ) )
			*point = info.parkingSpace;
		RA3WeaponStatuses::set( jet, "CLEARED_FOR_LANDING", TRUE );
		return TRUE;
	}
	if ( std::find( m_landingQueue.begin(), m_landingQueue.end(), id ) == m_landingQueue.end() )
		m_landingQueue.push_back( id );
	*point = queuePoint();
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::makeRoomOld()
{
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	for ( std::vector<ParkingPlaceInfo>::const_iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
	{
		Object *obj = it->m_objectInSpace != INVALID_ID ? TheGameLogic->findObjectByID( it->m_objectInSpace ) : nullptr;
		if ( obj == nullptr || obj->isEffectivelyDead() || parked < 0 || !RA3WeaponStatuses::isOn( obj, parked ) )
			continue;
		const BodyModuleInterface *body = obj->getBodyModule();
		if ( body == nullptr || body->getHealth() < body->getMaxHealth() || ra3AmmoShort( obj ) )
			continue;
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr )
			continue;
		const Coord3D at = queuePoint();
		ai->aiMoveToPosition( &at, CMD_FROM_AI );
		return;
	}
}

//-------------------------------------------------------------------------------------------------
ExitDoorType RA3ParkingPlaceBehavior::reserveDoorForExitOld( const ThingTemplate *objType, Object *specificObject )
{
	buildInfo();
	purgeDead();

	if ( objType == nullptr || objType->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
	{
		return DOOR_NONE_NEEDED;
	}

	if ( parkingDoorsFilterOn() )
	{
		const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
		if ( d->m_canParkFilter.isSet() &&
			!d->m_canParkFilter.matchesTemplate( objType, getObject()->getControllingPlayer(), getObject() ) )
		{
			return DOOR_NONE_AVAILABLE;
		}
	}

	ParkingPlaceInfo *ppi = findEmptyPPI();
	if ( ppi )
	{
		ppi->m_objectInSpace = INVALID_ID;
		ppi->m_reservedForExit = true;
		return ppi->m_door;
	}

	return DOOR_NONE_AVAILABLE;
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::exitObjectViaDoorOld( Object *newObj, ExitDoorType exitDoor )
{
	if ( exitDoor != DOOR_NONE_NEEDED )
	{
		ParkingPlaceInfo *ppi = nullptr;
		for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
		{
			if ( it->m_objectInSpace == INVALID_ID && it->m_reservedForExit == TRUE && it->m_door == exitDoor )
			{
				ppi = &( *it );
				break;
			}
		}

		if ( !ppi )
		{
			DEBUG_CRASH( ( "could not find the space. what?" ) );
			return;
		}

		ppi->m_objectInSpace = newObj->getID();
		ppi->m_reservedForExit = false;
	}

	RA3JetAIUpdate *ju = jetAIOf( newObj );
	Real parkingOffset = ju ? ju->friend_getParkingOffset() : 0.0f;
	Bool producedAtHelipad = newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD );
	const Bool ra3Slave = !producedAtHelipad && exitDoor == DOOR_NONE_NEEDED && ju == nullptr;
	if ( ra3Slave )
		producedAtHelipad = TRUE;

	PPInfo ppinfo;
	DUMPMATRIX3D( getObject()->getTransformMatrix() );
	DUMPCOORD3D( getObject()->getPosition() );
	if ( producedAtHelipad )
	{
		CRCDEBUG_LOG( ( "Produced at helipad (door = %d)", exitDoor ) );
		DEBUG_ASSERTCRASH( exitDoor == DOOR_NONE_NEEDED, ( "Hmm, unlikely" ) );
		const Bool ra3HelipadExitExact = TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!( CSE_LOGIC_ENV( "CSE_RA3_PARKING_HELIPAD_EXIT_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_PARKING_HELIPAD_EXIT_OLD" )[0] == '1' );
		const Bool producedFromAbove = rauGunshipFsmOn() && RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOfBit( 300 );
		Matrix3D mtx( 1 );
		Bool boneOk = !producedFromAbove && getObject()->getSingleLogicalBonePosition( helipadBone(), &ppinfo.hangarInternal, &mtx );
		if ( boneOk || ( !producedFromAbove && !ra3HelipadExitExact &&
			SageAssetManager::gameForEngineName( newObj->getTemplate()->getName().str() ) != Sage::Game::Uprising ) )
		{
			ppinfo.hangarInternalOrient = mtx.Get_Z_Rotation();
		}
		else
		{
			ppinfo.hangarInternal = *getObject()->getPosition();
			ppinfo.hangarInternalOrient = getObject()->getOrientation();
			if ( producedFromAbove )
			{
				if ( AIUpdateInterface *newAi = newObj->getAIUpdateInterface() )
					newAi->chooseLocomotorSet( LOCOMOTORSET_NORMAL );
				const Real aboveH = getRA3ParkingPlaceBehaviorModuleData()->m_producedAboveHeight > 0.0f
					? getRA3ParkingPlaceBehaviorModuleData()->m_producedAboveHeight : 300.0f;
				ppinfo.hangarInternal.z = getObject()->getPosition()->z + aboveH;
				newObj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_AIRBORNE_TARGET ) );
			}
			else if ( !ra3HelipadExitExact )
			{
				DEBUG_ASSERTCRASH( boneOk, ( "Could not get bone!" ) );
			}
		}
		ppinfo.parkingSpace = ppinfo.hangarInternal;
		ppinfo.parkingOrientation = ppinfo.hangarInternalOrient;
		if ( !producedFromAbove && getRA3ParkingPlaceBehaviorModuleData()->m_bones && parkingDoorsFilterOn() )
		{
			const RA3ParkingPlaceBehaviorModuleData *d = getRA3ParkingPlaceBehaviorModuleData();
			Object *host = getObject();
			Drawable *dr = host ? host->getDrawable() : nullptr;
			if ( host != nullptr )
			{
				const ModelConditionFlagType openTrans = kRA3ParkingDoorFlags[4][0];
				const ModelConditionFlagType openSteady = kRA3ParkingDoorFlags[4][1];
				const ModelConditionFlagType closeTrans = kRA3ParkingDoorFlags[4][2];
				const ModelConditionFlagType closeSteady = kRA3ParkingDoorFlags[4][3];
				if ( dr == nullptr || ( !dr->getModelConditionFlags().test( openTrans ) && !dr->getModelConditionFlags().test( openSteady ) ) )
				{
					ra3ClearDoorFlags( host, 4 );
					if ( d->m_doorOpenFrames > 0 )
						RA3WeaponStatuses::setTimedCondition( host, openTrans, TheGameLogic->getFrame() + d->m_doorOpenFrames );
					else
						host->setModelConditionState( openTrans );
				}
				const UnsignedInt totalClose = d->m_doorOpenFrames + d->m_doorCloseFrames;
				if ( dr == nullptr || ( !dr->getModelConditionFlags().test( closeTrans ) && !dr->getModelConditionFlags().test( closeSteady ) ) )
				{
					if ( totalClose > 0 )
						RA3WeaponStatuses::setTimedCondition( host, closeTrans, TheGameLogic->getFrame() + totalClose );
					else
						host->setModelConditionState( closeTrans );
				}
				if ( dr == nullptr || !dr->getModelConditionFlags().test( closeSteady ) )
					host->setModelConditionState( closeSteady );
			}
		}
	}
	else
	{
		CRCDEBUG_LOG( ( "Produced at hangar (door = %d)", exitDoor ) );
		DEBUG_ASSERTCRASH( exitDoor != DOOR_NONE_NEEDED, ( "Hmm, unlikely" ) );
		if ( !reserveSpace( newObj->getID(), parkingOffset, &ppinfo ) )
		{
			DEBUG_CRASH( ( "no spaces available, how did we get here?" ) );
			ppinfo.parkingSpace = *getObject()->getPosition();
			ppinfo.parkingOrientation = getObject()->getOrientation();
		}
	}
	DUMPCOORD3D( &ppinfo.hangarInternal );
	DUMPREAL( ppinfo.hangarInternalOrient );
	DUMPCOORD3D( &ppinfo.parkingSpace );
	DUMPREAL( ppinfo.parkingOrientation );

	newObj->setPosition( &ppinfo.hangarInternal );
	newObj->setOrientation( ppinfo.hangarInternalOrient );
	TheAI->pathfinder()->addObjectToPathfindMap( newObj );

	AIUpdateInterface *ai = newObj->getAIUpdateInterface();
	if ( ai && !ra3Slave )
	{
		Bool movedToRallyPoint = FALSE;
		if ( producedAtHelipad )
		{
			const Coord3D *rallyPoint = getRallyPoint();
			if ( rallyPoint )
			{
				ai->aiMoveToPosition( rallyPoint, CMD_FROM_AI );
				movedToRallyPoint = TRUE;
			}
		}
		if ( !movedToRallyPoint && ju != nullptr && getRA3ParkingPlaceBehaviorModuleData()->m_bones && RA3Pathfinder::ra3Rules4Game() &&
			!( CSE_LOGIC_ENV( "CSE_RA3_AIRFIELD_RALLY_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_AIRFIELD_RALLY_OLD" )[0] == '1' ) )
		{
			const Coord3D *rallyPoint = getRallyPoint();
			if ( rallyPoint )
			{
				SageMachine *sage = dynamic_cast<SageMachine *>( ai->getRootStateMachine() );
				if ( sage != nullptr && sage->isNative( 1007 ) && !( CSE_LOGIC_ENV( "CSE_RA3_RALLY1007_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_RALLY1007_OLD" )[0] == '1' ) )
				{
					ju->ra3TakeProducerLocation();
					sage->setGoalObject( nullptr );
					sage->setGoalPosition( rallyPoint );
					sage->enterGameState( 1007 );
				}
				else
					ai->aiMoveToPosition( rallyPoint, CMD_FROM_AI );
				movedToRallyPoint = TRUE;
			}
		}
		Bool enteredAirfield = FALSE;
		if ( !movedToRallyPoint && ju != nullptr && !newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) &&
			getRA3ParkingPlaceBehaviorModuleData()->m_bones && getObject()->isKindOf( KINDOF_FS_AIRFIELD ) &&
			RA3Pathfinder::ra3Rules4Game() &&
			!( CSE_LOGIC_ENV( "CSE_RA3_EXIT_CMD61_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_EXIT_CMD61_OLD" )[0] == '1' ) )
		{
			ju->ra3TakeProducerLocation();
			enteredAirfield = ju->ra3EnterAtExit( getObject() );
		}
		if ( !movedToRallyPoint && !enteredAirfield )
		{
			if ( !newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) && ju != nullptr && SageFsm::nativeRow( newObj, 54 ) &&
				RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_EXIT_TAXI_OLD") ) )
			{
				// (796E70, E1: command 61 at a field that does not take it is command 0 to where the field is; nothing of 1.12's
				// enters 1001 UnitAITaxiFromHangerState). CSE_RA3_EXIT_TAXI_OLD=1: Zero Hour's way out of the hangar, as before
				ai->aiMoveToPosition( getObject()->getPosition(), CMD_FROM_AI );
			}
			else if ( !newObj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
			{
				std::vector<Coord3D> exitPath;
				exitPath.push_back( ppinfo.parkingSpace );
				ai->aiFollowExitProductionPath( &exitPath, getObject(), CMD_FROM_AI );
			}
			else
			{
				const Bool heliExitOld = CSE_LOGIC_ENV( "CSE_RA3_HELI_EXIT_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_HELI_EXIT_OLD" )[0] == '1';
				const Bool ra3HelipadExitExact = TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
					!( CSE_LOGIC_ENV( "CSE_RA3_PARKING_HELIPAD_EXIT_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_PARKING_HELIPAD_EXIT_OLD" )[0] == '1' );
				const Bool leaveOnComplete = !ra3HelipadExitExact ||
					( rauGunshipFsmOn() && RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOfBit( 300 ) ) ||
					!RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOf() ||
					RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOfBit( 267 );
				if ( TheGlobalData->m_ra3Only && !heliExitOld && leaveOnComplete )
				{
					const Real queueDist = ra3HelipadExitExact
						? getRA3ParkingPlaceBehaviorModuleData()->m_queueDistance : 100.0f;
					Vector3 ahead( queueDist, 0.0f, 0.0f ), world;
					getObject()->getTransformMatrix()->Transform_Vector( *getObject()->getTransformMatrix(), ahead, &world );
					Coord3D dest;
					dest.set( world.X, world.Y, ra3HelipadExitExact ? world.Z : TheTerrainLogic->getGroundHeight( world.X, world.Y ) );
					ai->aiMoveToPosition( &dest, CMD_FROM_AI );
				}
				else
				{
					ai->aiMoveToPosition( &ppinfo.parkingSpace, CMD_FROM_AI );
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::unreserveDoorForExitOld( ExitDoorType exitDoor )
{
	if ( exitDoor != DOOR_NONE_NEEDED )
	{
		for ( std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin(); it != m_spaces.end(); ++it )
		{
			if ( it->m_door == exitDoor )
			{
				it->m_objectInSpace = INVALID_ID;
				it->m_reservedForExit = false;
				return;
			}
		}

		DEBUG_CRASH( ( "RA3ParkingPlaceBehavior::unreserveDoorForExit: door %d was not found", exitDoor ) );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ParkingPlaceBehavior::xferOld( Xfer *xfer, XferVersion version )
{
	Int i;

	if ( xfer->getXferMode() == XFER_LOAD )
	{
		buildInfoOld();
	}

	UnsignedByte spacesCount = m_spaces.size();
	xfer->xferUnsignedByte( &spacesCount );
	if ( xfer->getXferMode() == XFER_SAVE )
	{
		std::vector<ParkingPlaceInfo>::iterator it;
		for ( it = m_spaces.begin(); it != m_spaces.end(); ++it )
		{
			xfer->xferObjectID( &( ( *it ).m_objectInSpace ) );
			xfer->xferBool( &( ( *it ).m_reservedForExit ) );
		}
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		ObjectID objectID;
		Bool reservedForExit;

		std::vector<ParkingPlaceInfo>::iterator it = m_spaces.begin();
		for ( i = 0; i < spacesCount; ++i )
		{
			xfer->xferObjectID( &objectID );
			xfer->xferBool( &reservedForExit );

			if ( it != m_spaces.end() )
			{
				( *it ).m_objectInSpace = objectID;
				( *it ).m_reservedForExit = reservedForExit;
				++it;
			}
		}
	}

	UnsignedByte runwaysCount = 0;		// (none; a file from before may say so many)
	xfer->xferUnsignedByte( &runwaysCount );
	for ( i = 0; i < runwaysCount; ++i )
	{
		ObjectID nobody = INVALID_ID;
		Bool no = FALSE;
		xfer->xferObjectID( &nobody );
		xfer->xferObjectID( &nobody );
		xfer->xferBool( &no );
	}

	UnsignedByte healCount = m_healing.size();
	xfer->xferUnsignedByte( &healCount );
	if ( xfer->getXferMode() == XFER_SAVE )
	{
		std::list<HealingInfo>::iterator it;
		for ( it = m_healing.begin(); it != m_healing.end(); ++it )
		{
			xfer->xferObjectID( &( ( *it ).m_gettingHealedID ) );
			xfer->xferUnsignedInt( &( ( *it ).m_healStartFrame ) );
		}
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_healing.clear();
		for ( i = 0; i < healCount; ++i )
		{
			HealingInfo info;
			xfer->xferObjectID( &info.m_gettingHealedID );
			xfer->xferUnsignedInt( &info.m_healStartFrame );
			m_healing.push_back( info );
		}
	}

	if ( version >= 2 )
	{
		xfer->xferCoord3D( &m_heliRallyPoint );
		xfer->xferBool( &m_heliRallyPointExists );
	}

	if ( version >= 3 )
	{
		xfer->xferUnsignedInt( &m_nextHealFrame );
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_nextHealFrame = 0;
	}

	if ( version >= 4 )
	{
		UnsignedShort queued = (UnsignedShort)m_landingQueue.size();
		xfer->xferUnsignedShort( &queued );
		if ( xfer->getXferMode() == XFER_LOAD )
			m_landingQueue.assign( queued, INVALID_ID );
		for ( UnsignedShort n = 0; n < queued; ++n )
			xfer->xferObjectID( &m_landingQueue[n] );
	}
	else if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_landingQueue.clear();
	}
}
