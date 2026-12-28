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

// RA3SpawnBehaviorOld.inl -- RA3SpawnBehavior before its steps were Red Alert 3's own (GGC_RA3_SPAWN_STEPS_OLD=1), and Command & Conquer 3's and Kane's
// Wrath's. Part of RA3SpawnBehavior.cpp; to go with the switch

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpawnBehavior::updateOld()
{
	if ( getRA3SpawnBehaviorModuleData()->m_killOnDisabled && killOn() &&
		( getObject()->isDisabledByType( DISABLED_EMP ) || getObject()->isDisabledByType( DISABLED_UNDERPOWERED ) ) )
	{
		killSlaves( "EMPed or underpowered" );
		return UPDATE_SLEEP_NONE;
	}
	const Bool rauStreamSlave = !( GGC_LOGIC_ENV( "GGC_RAU_COMPAT_OLD" ) && GGC_LOGIC_ENV( "GGC_RAU_COMPAT_OLD" )[0] == '1' ) &&
		!( GGC_LOGIC_ENV( "GGC_RAU_STREAM_SLAVE_OLD" ) && GGC_LOGIC_ENV( "GGC_RAU_STREAM_SLAVE_OLD" )[0] == '1' );
	if ( getRA3SpawnBehaviorModuleData()->m_killWhenInvalid && rauStreamSlave )
	{
		Bool statusValid = TRUE;
		for ( const AsciiString &st : getRA3SpawnBehaviorModuleData()->m_requiredStatus )
			if ( !RA3WeaponStatuses::isOn( getObject(), st.str() ) )
				statusValid = FALSE;
		for ( const AsciiString &st : getRA3SpawnBehaviorModuleData()->m_forbiddenStatus )
			if ( RA3WeaponStatuses::isOn( getObject(), st.str() ) )
				statusValid = FALSE;
		if ( !statusValid )
		{
			if ( !m_spawnIDs.empty() )
				killSlaves( "object status invalid" );
			return UPDATE_SLEEP_NONE;
		}
	}

	if ( m_aggregateHealth )
	{
		computeAggregateStates();
	}

	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();
	if ( !m_initialBurstTimesInited )
	{
		m_initialBurstTimesInited = TRUE;

		Bool runtimeProduced = getObject()->getProducerID() != INVALID_ID;
		Int now = TheGameLogic->getFrame();
		Int burstInitCount = m_initialBurstCountdown;
		for ( int listIndex = 0; listIndex < md->m_spawnNumberData; listIndex++ )
		{
			if ( md->m_initialBurst > 0 )
			{
				UnsignedInt birthFrame = now;
				if ( runtimeProduced && burstInitCount > 0 )
				{
					--burstInitCount;
					birthFrame += ( listIndex * RA3_SPAWN_DELAY_MIN_FRAMES );
				}
				m_replacementTimes.push_back( runtimeProduced );
			}
			else
			{
				m_replacementTimes.push_back( listIndex );
			}
		}
	}

	const Bool fastUnitSpawn = md->m_killWhenInvalid && rauStreamSlave;
	if ( !fastUnitSpawn && --m_framesToWait > 0 )
	{
		return UPDATE_SLEEP_NONE;
	}

	m_framesToWait = fastUnitSpawn ? 1 : SPAWN_UPDATE_RATE;

	if ( shouldTryToSpawn() )
	{
		intListIterator iterator = m_replacementTimes.begin();
		while ( iterator != m_replacementTimes.end() )
		{
			Int replacementTime = *iterator;
			UnsignedInt currentTime = TheGameLogic->getFrame();
			if ( fastUnitSpawn ? ( currentTime >= (UnsignedInt)replacementTime ) : ( currentTime > (UnsignedInt)replacementTime ) )
			{
				if ( createSpawn() )
					iterator = m_replacementTimes.erase( iterator );
				else
					iterator++;
			}
			else
				iterator++;
		}

		if ( md->m_isOneShotData && ( m_oneShotCountdown <= 0 ) )
			stopSpawning();
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
namespace
{
struct RA3OrphanData
{
	const ThingTemplate *m_matchTemplate = nullptr;
	Object *m_source = nullptr;
	Object *m_closest = nullptr;
	Real m_closestDistSq = 99999999.9f;
};

static void findClosestRA3Orphan( Object *obj, void *userData )
{
	RA3OrphanData *orphanData = static_cast<RA3OrphanData *>( userData );
	if ( obj->getTemplate()->isEquivalentTo( orphanData->m_matchTemplate ) == FALSE )
		return;
	if ( obj->getProducerID() != INVALID_ID )
		return;
	Real distSq = ThePartitionManager->getDistanceSquared( orphanData->m_source, obj, FROM_CENTER_2D );
	if ( distSq < orphanData->m_closestDistSq )
	{
		orphanData->m_closest = obj;
		orphanData->m_closestDistSq = distSq;
	}
}
}

//-------------------------------------------------------------------------------------------------
Object *RA3SpawnBehavior::reclaimOrphanSpawn()
{
	Player *player = getObject()->getControllingPlayer();
	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();

	RA3OrphanData orphanData;
	AsciiString prevName;
	for ( std::vector<AsciiString>::const_iterator tempName = md->m_spawnTemplateNameData.begin();
		tempName != md->m_spawnTemplateNameData.end();
		++tempName )
	{
		if ( prevName.compare( *tempName ) )
			continue;
		orphanData.m_matchTemplate = TheThingFactory->findTemplate( *tempName );
		orphanData.m_source = getObject();
		orphanData.m_closest = nullptr;
		orphanData.m_closestDistSq = 99999999.9f;
		player->iterateObjects( findClosestRA3Orphan, &orphanData );
		prevName = *tempName;
	}

	return orphanData.m_closest;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpawnBehavior::createSpawnOld()
{
	Object *parent = getObject();
	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();
	if ( md->m_spawnTemplateNameData.empty() )
		return FALSE;

	ExitInterface *exitInterface = parent->getObjectExitInterface();
	ExitDoorType exitDoor = DOOR_NONE_NEEDED;
	if ( exitInterface == nullptr )
	{
		const Bool ra3AllowNoExit = ( TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_NOEXIT_INSIDE_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SPAWN_NOEXIT_INSIDE_OLD" )[0] == '1' ) ) ||
			( RA3CombinedInfoModule::combinedInfoOn() && ( Sage::tiberiumGame() || md->m_combineOnCreate ) );
		if ( !ra3AllowNoExit && ( !TheGlobalData->m_ra3Only ||
			SageAssetManager::gameForEngineName( parent->getTemplate()->getName().str() ) != Sage::Game::Uprising ) )
		{
			DEBUG_ASSERTCRASH( exitInterface != nullptr, ( "Something cannot have RA3SpawnBehavior without an exit interface" ) );
			return FALSE;
		}
	}
	else
	{
		exitDoor = exitInterface->reserveDoorForExit( nullptr, nullptr );
		if ( exitDoor == DOOR_NONE_AVAILABLE )
			return FALSE;
	}

	Object *newSpawn = nullptr;
	Bool reclaimedOrphan = FALSE;
	if ( md->m_canReclaimOrphans && md->m_isOneShotData == FALSE )
	{
		newSpawn = reclaimOrphanSpawn();
		if ( newSpawn )
			reclaimedOrphan = TRUE;
	}

	if ( newSpawn == nullptr )
	{
		m_spawnTemplate = TheThingFactory->findTemplate( *m_templateNameIterator );
		newSpawn = TheThingFactory->newObject( m_spawnTemplate, parent->getTeam() );
		if ( newSpawn != nullptr )
		{
			if ( RA3ObjectExtension::purchasePriceOn() && md->m_setPurchasePrice && parent->getControllingPlayer() != nullptr )
				RA3ObjectExtension::setPurchasePrice(newSpawn, (Real)m_spawnTemplate->calcCostToBuild( parent->getControllingPlayer() ) );
			if ( TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_PRODUCE_FADE_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SPAWN_PRODUCE_FADE_OLD" )[0] == '1' ) &&
				md->m_fadeInFrames > 0 )
			{
				if ( Drawable *dr = newSpawn->getDrawable() )
					dr->fadeIn( md->m_fadeInFrames );
			}
		}

		newSpawn->getControllingPlayer()->onUnitCreated( parent, newSpawn );

		++m_templateNameIterator;
		if ( m_templateNameIterator == md->m_spawnTemplateNameData.end() )
		{
			m_templateNameIterator = md->m_spawnTemplateNameData.begin();
		}
	}

	newSpawn->setProducer( parent );

	for ( BehaviorModule **update = newSpawn->getBehaviorModules(); *update; ++update )
	{
		SlavedUpdateInterface *sdu = ( *update )->getSlavedUpdateInterface();
		if ( sdu != nullptr )
		{
			sdu->onEnslave( parent );
			break;
		}
	}

	m_spawnIDs.push_back( newSpawn->getID() );
	if ( ra3SpawnLog() )
		fprintf( stderr, "[ra3spawn] frame %u %u %s makes %u %s for player %d\n", TheGameLogic->getFrame(), (unsigned)parent->getID(),
			parent->getTemplate()->getName().str(), (unsigned)newSpawn->getID(), newSpawn->getTemplate()->getName().str(),
			newSpawn->getControllingPlayer() ? (int)newSpawn->getControllingPlayer()->getPlayerIndex() : -1 );

	if ( reclaimedOrphan == FALSE )
	{
		if ( exitInterface == nullptr )
		{
			Coord3D at = *parent->getPosition();
			newSpawn->setPosition( &at );
			newSpawn->setOrientation( parent->getOrientation() );
		}
		else if ( md->m_exitByBudding )
		{
			Bool barracksExitSuccess = FALSE;
			if ( m_initialBurstCountdown > 0 )
			{
				Object *barracks = TheGameLogic->findObjectByID( parent->getProducerID() );
				if ( barracks && barracks->isKindOf( KINDOF_STRUCTURE ) )
				{
					ExitInterface *barracksExitInterface = barracks->getObjectExitInterface();
					if ( barracksExitInterface )
					{
						ExitDoorType barracksDoor = barracksExitInterface->reserveDoorForExit( nullptr, nullptr );
						barracksExitInterface->exitObjectViaDoor( newSpawn, barracksDoor );
						newSpawn->setProducer( parent );
						--m_initialBurstCountdown;
						barracksExitSuccess = TRUE;
					}
				}
			}

			if ( !barracksExitSuccess )
			{
				Object *budHost = nullptr;
				Real closest = 999999.9f;
				for ( objectIDListIterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
				{
					Object *curSpawn = TheGameLogic->findObjectByID( *iter );
					if ( curSpawn && curSpawn != newSpawn )
					{
						Real tapeMeasure = ThePartitionManager->getDistanceSquared( curSpawn, parent, FROM_CENTER_2D );
						if ( tapeMeasure < closest )
						{
							closest = tapeMeasure;
							budHost = curSpawn;
						}
					}
				}
				exitInterface->exitObjectByBudding( newSpawn, budHost );
			}
		}
		else
		{
			exitInterface->exitObjectViaDoor( newSpawn, exitDoor );
			if ( md->m_spawnInsideBuilding && RA3Pathfinder::ra3Rules4Game() &&
				!( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_INSIDE_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SPAWN_INSIDE_OLD" )[0] == '1' ) )
			{
				Coord3D at = *parent->getPosition();
				newSpawn->setPosition( &at );
				if ( TheGlobalData != nullptr && TheGlobalData->m_ra3Only &&
					!( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_NOEXIT_INSIDE_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SPAWN_NOEXIT_INSIDE_OLD" )[0] == '1' ) )
				{
					newSpawn->setOrientation( parent->getOrientation() );
				}
			}
		}
		if ( RA3CombinedInfoModule::combinedInfoOn() )
		{
			if ( reclaimedOrphan == FALSE )
			{
				for ( BehaviorModule **m = newSpawn->getBehaviorModules(); *m; ++m )
					if ( CreateModuleInterface *create = ( *m )->getCreate() )
						create->onBuildComplete();
			}
			if ( md->m_passExperienceToSpawned )
			{
				const VeterancyLevel parentVet = parent->getVeterancyLevel();
				RA3ObjectExtension *ext = RA3ObjectExtension::get( newSpawn );
				if ( RA3ExperienceTracker *rxp = ext ? static_cast<RA3ExperienceTracker *>( ext->getExperienceSnapshot() ) : nullptr )
					rxp->setVeterancyLevel( parentVet, FALSE );
				else if ( ExperienceTracker *xp = newSpawn->getExperienceTracker() )
					xp->setVeterancyLevel( parentVet, FALSE );
			}
			if ( md->m_combineOnCreate )
			{
				if ( RA3AIUpdateInterface *sai = RA3AIUpdateInterface::of( newSpawn ) )
					sai->combineWith( parent );
			}
		}
		RA3Scripts::notifyObjectReady( newSpawn );
	}
	else if ( exitInterface != nullptr )
	{
		exitInterface->unreserveDoorForExit( exitDoor );
	}

	if ( md->m_isOneShotData )
		m_oneShotCountdown--;

	if ( m_spawnCount == RA3_NONE_SPAWNED_YET )
		m_spawnCount = 1;
	else
		++m_spawnCount;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpawnBehavior::shouldTryToSpawnOld()
{
	const RA3SpawnBehaviorModuleData *modData = getRA3SpawnBehaviorModuleData();

	if ( !m_active )
		return FALSE;
	if ( getObject()->getStatusBits().test( OBJECT_STATUS_RECONSTRUCTING ) && modData->m_isOneShotData )
	{
		stopSpawning();
		return FALSE;
	}
	if ( getObject()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		return FALSE;
	if ( getObject()->isNeutralControlled() )
		return FALSE;
	for ( const AsciiString &st : modData->m_requiredStatus )
		if ( !RA3WeaponStatuses::isOn( getObject(), st.str() ) )
			return FALSE;
	for ( const AsciiString &st : modData->m_forbiddenStatus )
		if ( RA3WeaponStatuses::isOn( getObject(), st.str() ) )
			return FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::computeAggregateStates()
{
	if ( !m_aggregateHealth )
		return;

	Object *obj = getObject();
	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();

	Int spawnCount = 0;
	Int spawnCountMax = md->m_spawnNumberData;
	Coord3D avgSpawnPos;
	avgSpawnPos.set( 0, 0, 0 );
	Real acrHealth = 0.0f;
	Real avgHealthMax = 0.0f;

	RA3ExperienceTracker *expTracker = RA3ObjectExtension::experienceTracker(obj);
	VeterancyLevel vetLevel = expTracker ? expTracker->getVeterancyLevel() : LEVEL_REGULAR;

	Bool SomebodyIsSelected = FALSE;
	Bool SomebodyIsNotSelected = FALSE;

	Drawable *spawnDraw = nullptr;
	Object *currentSpawn = nullptr;

	m_selfTaskingSpawnCount = 0;

	for ( objectIDListIterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
	{
		currentSpawn = TheGameLogic->findObjectByID( *iter );
		if ( currentSpawn )
		{
			for ( BehaviorModule **update = currentSpawn->getBehaviorModules(); *update; ++update )
			{
				SlavedUpdateInterface *sdu = ( *update )->getSlavedUpdateInterface();
				if ( sdu != nullptr )
				{
					m_selfTaskingSpawnCount += ( sdu->isSelfTasking() );
					break;
				}
			}

			VeterancyLevel spawnVetLevel = currentSpawn->getVeterancyLevel();
			if ( spawnVetLevel > vetLevel && expTracker )
				expTracker->setVeterancyLevel( spawnVetLevel );
			else if ( spawnVetLevel < vetLevel && RA3ObjectExtension::experienceTracker(currentSpawn) )
				RA3ObjectExtension::experienceTracker(currentSpawn)->setVeterancyLevel( vetLevel );

			avgSpawnPos.add( *currentSpawn->getPosition() );

			BodyModuleInterface *body = currentSpawn->getBodyModule();
			acrHealth += body->getHealth();
			avgHealthMax += body->getMaxHealth();

			spawnDraw = currentSpawn->getDrawable();
			if ( spawnDraw->isSelected() )
				SomebodyIsSelected = TRUE;
			else
				SomebodyIsNotSelected = TRUE;

			spawnCount++;
		}
	}

	if ( SomebodyIsSelected && ( !obj->getDrawable()->isSelected() || SomebodyIsNotSelected ) )
	{
		GameMessage *teamMsg = TheMessageStream->appendMessage( GameMessage::MSG_CREATE_SELECTED_GROUP );
		teamMsg->appendBooleanArgument( FALSE );

		if ( SomebodyIsNotSelected )
		{
			for ( objectIDListIterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
			{
				currentSpawn = TheGameLogic->findObjectByID( *iter );
				if ( currentSpawn )
				{
					spawnDraw = currentSpawn->getDrawable();
					if ( !spawnDraw->isSelected() )
					{
						TheInGameUI->selectDrawable( spawnDraw );
						TheInGameUI->setDisplayedMaxWarning( FALSE );
						teamMsg->appendBooleanArgument( FALSE );
						teamMsg->appendObjectIDArgument( currentSpawn->getID() );
					}
				}
			}
		}
		if ( !obj->getDrawable()->isSelected() )
		{
			TheInGameUI->selectDrawable( obj->getDrawable() );
			TheInGameUI->setDisplayedMaxWarning( FALSE );
			teamMsg->appendBooleanArgument( FALSE );
			teamMsg->appendObjectIDArgument( obj->getID() );
		}
	}

	avgSpawnPos.scale( 1.0f / spawnCount );
	avgSpawnPos.sub( *obj->getPosition() );
	obj->setHealthBoxOffset( avgSpawnPos );

	if ( spawnCount )
	{
		avgHealthMax /= spawnCount;
		Real perfectTotalHealth = avgHealthMax * spawnCountMax;
		Real actualHealth = acrHealth / perfectTotalHealth;
		obj->getBodyModule()->setInitialHealth( 100.0f * actualHealth );
	}
	else
	{
		obj->getBodyModule()->setInitialHealth( 0 );
	}

	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ) );
}
