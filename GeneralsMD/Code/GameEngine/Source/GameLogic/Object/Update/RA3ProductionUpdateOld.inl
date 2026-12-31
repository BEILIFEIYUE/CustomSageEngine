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

// RA3ProductionUpdateOld.inl -- RA3ProductionUpdate before its own steps were Red Alert 3's (CSE_RA3_PRODUCTION_STEPS_OLD=1), and Command &
// Conquer 3's and Kane's Wrath's. Part of RA3ProductionUpdate.cpp; to go with the switch

//-------------------------------------------------------------------------------------------------
CanMakeType RA3ProductionUpdate::canQueueCreateUnitOld( const ThingTemplate *unitType ) const
{
	ParkingPlaceBehaviorInterface *pp = nullptr;
	for ( BehaviorModule **i = getObject()->getBehaviorModules(); *i; ++i )
	{
		if ( ( pp = ( *i )->getParkingPlaceBehaviorInterface() ) != nullptr )
		{
			if ( pp->shouldReserveDoorWhenQueued( unitType ) && !pp->hasAvailableSpaceFor( unitType ) )
				return CANMAKE_PARKING_PLACES_FULL;
		}
	}

	if ( RA3ParkingPlaceBehavior::aircraftSpotsFull( getObject()->getControllingPlayer(), unitType ) )
		return CANMAKE_PARKING_PLACES_FULL;

	if ( m_productionCount >= getRA3ProductionUpdateModuleData()->m_maxQueueEntries )
		return CANMAKE_QUEUE_FULL;

	return CANMAKE_OK;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::queueRA3UpgradeOld( const RA3UpgradeTemplate *upgrade )
{
	if ( upgrade == nullptr || !TheRA3UpgradeCenter )
		return FALSE;

	Player *player = getObject()->getControllingPlayer();

	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER &&
		!upgradePaysAsBuilt( getObject() ) && TheRA3UpgradeCenter->canAffordUpgrade( player, upgrade ) == FALSE )
		return FALSE;
	else if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT &&
		( RA3ObjectExtension::hasUpgrade(getObject(), upgrade ) == TRUE || RA3ObjectExtension::affectedByUpgrade(getObject(), upgrade ) == FALSE ) )
		return FALSE;

	if ( isRA3UpgradeInQueue( upgrade ) == TRUE )
		return FALSE;

	if ( !RA3ObjectExtension::canProduceUpgrade(getObject(), upgrade ) )
		return FALSE;

	if ( !upgrade->allows( getObject() ) )
		return FALSE;

	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER &&
		( RA3Player::of(player)->hasRA3UpgradeComplete( upgrade ) || RA3Player::of(player)->hasRA3UpgradeInProduction( upgrade ) ) )
		return FALSE;

	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER )
	{
		if ( const RA3StorePurchasedUpgradeBehavior *spu = RA3StorePurchasedUpgradeBehavior::of( getObject() ) )
		{
			if ( !spu->hasRoomForUpgrade() || m_productionCount > 0 )
				return FALSE;
		}
	}

	if ( m_productionCount >= getRA3ProductionUpdateModuleData()->m_maxQueueEntries )
	{
		DEBUG_CRASH( ( "Production Queue is full... how did we get here?" ) );
		return FALSE;
	}

	Money *money = player->getMoney();
	const Bool ra3Pays = upgradePaysAsBuilt( getObject() );
	if ( !ra3Pays )
		money->withdraw( upgrade->calcCostToBuild( player ) );

	RA3ProductionEntry *production = newInstance( RA3ProductionEntry );
	production->m_type = PRODUCTION_UPGRADE;
	production->m_ra3UpgradeToResearch = upgrade;
	production->m_productionID = PRODUCTIONID_INVALID;
	if ( ra3Pays )
	{
		production->m_paysAsBuilt = TRUE;
		production->m_cost = upgrade->calcCostToBuild( player );
		production->m_paid = 0;
	}

	addToProductionQueue( production );
	RA3Player::of(player)->addRA3Upgrade( upgrade, RA3_UPGRADE_STATUS_IN_PRODUCTION );

	if ( TheGlobalData && TheGlobalData->m_ra3Only && TheEva )
		RA3Eva::get()->playRA3Upgrade( upgrade, "productionStarted", player );

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::queueCreateUnitOld( const ThingTemplate *unitType, ProductionID productionID )
{
	const RA3ProductionUpdateModuleData *data = getRA3ProductionUpdateModuleData();

	const CanMakeType canMake = TheBuildAssistant->canMakeUnit( getObject(), unitType );
	if ( canMake != CANMAKE_OK )
	{
		if ( canMake == CANMAKE_QUEUE_FULL && TheGlobalData->m_ra3Only && TheEva )
			RA3Eva::get()->playRA3Of( unitType, "cannotBuildDueToFullBuildQueue", getObject()->getControllingPlayer() );
		return FALSE;
	}

	ExitDoorType exitDoor = DOOR_NONE_AVAILABLE;

	ParkingPlaceBehaviorInterface *pp = nullptr;
	for ( BehaviorModule **i = getObject()->getBehaviorModules(); *i; ++i )
	{
		if ( ( pp = ( *i )->getParkingPlaceBehaviorInterface() ) != nullptr )
		{
			if ( pp->shouldReserveDoorWhenQueued( unitType ) )
			{
				ExitInterface *exitInterface = getObject()->getObjectExitInterface();
				if ( exitInterface )
					exitDoor = exitInterface->reserveDoorForExit( unitType, nullptr );
				if ( exitDoor == DOOR_NONE_AVAILABLE )
					return FALSE;
				break;
			}
		}
	}

	if ( m_productionCount >= data->m_maxQueueEntries )
	{
		DEBUG_CRASH( ( "Production Queue is full... how did we get here?" ) );
		return FALSE;
	}

	Player *player = getObject()->getControllingPlayer();
	Money *money = player->getMoney();
	const Bool payBuilt = paysAsBuilt( getObject() );
	const Int cost = unitType->calcCostToBuild( player );
	if ( !payBuilt )
		money->withdraw( cost );

	RA3ProductionEntry *production = newInstance( RA3ProductionEntry );
	production->m_paysAsBuilt = payBuilt;
	production->m_cost = cost;
	production->m_paid = payBuilt ? 0 : cost;

	production->m_productionQuantityTotal = 1;
	production->m_productionQuantityProduced = 0;
	for ( std::vector<QuantityModifier>::const_iterator it = data->m_quantityModifiers.begin(); it != data->m_quantityModifiers.end(); ++it )
	{
		const ThingTemplate *productionTemplate = TheThingFactory->findTemplate( it->m_templateName );
		if ( productionTemplate && productionTemplate->isEquivalentTo( unitType ) )
		{
			production->m_productionQuantityTotal = it->m_quantity;
			break;
		}
	}

	production->m_type = PRODUCTION_UNIT;
	production->m_objectToProduce = unitType;
	production->m_productionID = productionID;
	production->m_exitDoor = exitDoor;

	if ( exitDoor != DOOR_NONE_AVAILABLE )
		RA3ParkingPlaceBehavior::aircraftQueued( player, unitType );
	addToProductionQueue( production );

	if ( TheGlobalData->m_ra3Only && TheEva )
		RA3Eva::get()->playRA3Of( unitType, "productionStarted", player );

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::cancelAllUnitsOfTypeOld( const ThingTemplate *unitType )
{
	for ( RA3ProductionEntry *production = m_productionQueue; production; )
	{
		if ( production->getProductionType() == PRODUCTION_UNIT &&
			production->getProductionObject() == unitType )
		{
			RA3ProductionEntry *temp = static_cast<RA3ProductionEntry *>( production->m_next );
			cancelUnitCreate( production );
			production = temp;
		}
		else
		{
			production = static_cast<RA3ProductionEntry *>( production->m_next );
		}
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ProductionUpdate::updateOld()
{
	Object *us = getObject();
	if ( m_constructionQueue != nullptr && m_constructionQueue->isAwake() && !us->getDisabledFlags().any() )
		m_constructionQueue->stepUpdate();

	RA3ProductionEntry *production = m_productionQueue;
	const RA3ProductionUpdateModuleData *d = getRA3ProductionUpdateModuleData();
	UnsignedInt now = TheGameLogic->getFrame();

	CC3KWBodyFilterExtensions::syncMetaUnitQueueModelCondition(
		us, ( production != nullptr && production->m_type == PRODUCTION_UNIT ) ? production->m_objectToProduce : nullptr );
	if ( d->m_numDoorAnimations > 0 )
		updateDoors();

	if ( m_constructionCompleteFrame )
	{
		if ( now - m_constructionCompleteFrame > d->m_constructionCompleteDuration )
		{
			m_constructionCompleteFrame = 0;
			m_clearFlags.set( MODELCONDITION_CONSTRUCTION_COMPLETE, true );
			m_setFlags.set( MODELCONDITION_CONSTRUCTION_COMPLETE, false );
			m_flagsDirty = TRUE;
		}
	}

	if ( m_flagsDirty == TRUE )
	{
		Drawable *draw = us->getDrawable();
		if ( draw )
			draw->clearAndSetModelConditionFlags( m_clearFlags, m_setFlags );
		m_clearFlags.clear();
		m_setFlags.clear();
		m_flagsDirty = FALSE;
	}

	if ( production == nullptr )
		return UPDATE_SLEEP_NONE;

	if ( us->getStatusBits().test( OBJECT_STATUS_SOLD ) )
		return UPDATE_SLEEP_NONE;

	Player *player = us->getControllingPlayer();
	if ( player == nullptr )
	{
		removeFromProductionQueue( production );
		deleteInstance( production );
		return UPDATE_SLEEP_NONE;
	}

	if ( production->getProductionType() == PRODUCTION_UNIT &&
		player->allowedToBuild( production->getProductionObject() ) == FALSE )
	{
		if ( !production->getProductionObject()->isKindOf( KINDOF_DOZER ) )
		{
			if ( cancelUnitCreate( production ) )
				return UPDATE_SLEEP_NONE;
		}
	}

	const Bool ra3Tail = ra3DepQueueTailOn();
	auto ra3Current = [&]() -> RA3ProductionEntry *
	{
		RA3ProductionEntry *e = m_productionQueue;
		const Bool byType = RA3ProductionUpdate::holdByType();
		while ( e != nullptr && ( ( byType && e->m_onHold ) || ra3Code6( player, us, e ) ) )
			e = static_cast<RA3ProductionEntry *>( e->m_next );
		return e;
	};
	if ( ra3Tail )
	{
		production = ra3Current();
		if ( production == nullptr || production->m_onHold )
			return UPDATE_SLEEP_NONE;
		const RA3UpgradeTemplate *cur = production->m_type == PRODUCTION_UPGRADE ? production->m_ra3UpgradeToResearch : nullptr;
		if ( cur && cur->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && ( !RA3ObjectExtension::affectedByUpgrade(us, cur ) || !cur->allows( us ) ) )
		{
			if ( getenv( "CSE_RA3_DEP_LOG" ) )
				fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled\n", now, us->getTemplate()->getName().str(), (unsigned)us->getID(),
					cur->getUpgradeName().str() );
			cancelUpgrade( production );
			return UPDATE_SLEEP_NONE;
		}
		const ThingTemplate *unit = production->m_type == PRODUCTION_UNIT ? production->m_objectToProduce : nullptr;
		const RA3GameDependency *unitDep = unit ? RA3GameDependency::findForTemplate( unit ) : nullptr;
		if ( unit && unit->getBuildable() == BSTATUS_YES && unitDep && !unitDep->isEmpty() && ra3UnitDepCode( player, us, unit ) != 0 )
			for ( RA3ProductionEntry *e = m_productionQueueTail; e; e = static_cast<RA3ProductionEntry *>( e->m_prev ) )
			{
				const Int code = e->m_type == PRODUCTION_UNIT ? ra3UnitDepCode( player, us, e->m_objectToProduce ) : 0;
				if ( code != 0 && code != 6 )
				{
					if ( getenv( "CSE_RA3_DEP_LOG" ) )
						fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled (code %d, from the tail)\n", now, us->getTemplate()->getName().str(),
							(unsigned)us->getID(), e->m_objectToProduce->getName().str(), (int)code );
					cancelUnitCreate( e );
					return UPDATE_SLEEP_NONE;
				}
			}
	}
	if ( !ra3Tail && ra3DepQueueCancelOn() )
	{
		const RA3UpgradeTemplate *head = production->m_type == PRODUCTION_UPGRADE ? production->m_ra3UpgradeToResearch : nullptr;
		if ( head && head->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && ( !RA3ObjectExtension::affectedByUpgrade(us, head ) || !head->allows( us ) ) )
		{
			if ( getenv( "CSE_RA3_DEP_LOG" ) )
				fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled\n", now, us->getTemplate()->getName().str(), (unsigned)us->getID(),
					head->getUpgradeName().str() );
			cancelUpgrade( production );
			return UPDATE_SLEEP_NONE;
		}
		if ( production->m_type == PRODUCTION_UNIT && ra3UnitDepFails( player, us, production->m_objectToProduce ) )
			for ( RA3ProductionEntry *e = m_productionQueue; e; e = static_cast<RA3ProductionEntry *>( e->m_next ) )
				if ( e->m_type == PRODUCTION_UNIT && ra3UnitDepFails( player, us, e->m_objectToProduce ) )
				{
					if ( getenv( "CSE_RA3_DEP_LOG" ) )
						fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled\n", now, us->getTemplate()->getName().str(), (unsigned)us->getID(),
							e->m_objectToProduce->getName().str() );
					cancelUnitCreate( e );
					return UPDATE_SLEEP_NONE;
				}
	}
	if ( !ra3Tail && ( RA3ProductionUpdate::holdByType() || RA3TechUpgradeReceiver::ra3TechSourceOn() ) )
	{
		production = ra3Current();
		if ( production == nullptr )
			return UPDATE_SLEEP_NONE;
	}
	if ( production->m_onHold )
		return UPDATE_SLEEP_NONE;

	Int totalProductionFrames;
	if ( production->m_type == PRODUCTION_UNIT )
		totalProductionFrames = production->m_objectToProduce->calcTimeToBuild( player );
	else
		totalProductionFrames = production->m_ra3UpgradeToResearch ? production->m_ra3UpgradeToResearch->calcTimeToBuild( player ) : 1;

	if ( ra3AttrModProductionOn() )
	{
		const SageAttributeModifierPool *pool = SageAttributeModifierPool::of( us );
		if ( pool && pool->has( SageAttributeModifierPool::PRODUCTION ) )
		{
			totalProductionFrames = (Int)( INT_TO_REAL( totalProductionFrames ) / pool->multiplier( SageAttributeModifierPool::PRODUCTION ) );
			if ( totalProductionFrames < 1 )
				totalProductionFrames = 1;
		}
	}

	const Bool ra3FloatSum = ( production->m_type == PRODUCTION_UPGRADE && ra3UpgradeFloatSumOn() ) ||
		( production->m_type == PRODUCTION_UNIT && ra3UnitFloatSumOn() );
	if ( ra3FloatSum )
	{
		const Real step = 100.0f / INT_TO_REAL( totalProductionFrames < 1 ? 1 : totalProductionFrames );
		Real next = production->m_percentComplete + step;
		if ( next >= 100.0f )
			next = 100.0f;
		if ( production->m_paysAsBuilt )
		{
			Real share = INT_TO_REAL( production->m_cost ) * next;
			share = share * 0.01f;
			Int due = (Int)(Real)ceil( (double)share );
			if ( due > production->m_cost )
				due = production->m_cost;
			if ( production->m_paid < due )
			{
				const Int pay = due - production->m_paid;
				Money *money = player->getMoney();
				if ( money->countMoney() < (UnsignedInt)pay )
					return UPDATE_SLEEP_NONE;
				money->withdraw( pay, FALSE );
				production->m_paid += pay;
			}
		}
		production->m_percentComplete = next;
		production->m_framesUnderConstruction++;
		const Bool notedPrice = production->m_type == PRODUCTION_UNIT || ( ra3UnitFloatSumOn() && production->m_paysAsBuilt );
		if ( ( notedPrice ? production->m_cost : ( production->m_ra3UpgradeToResearch ? production->m_ra3UpgradeToResearch->calcCostToBuild( player ) : 0 ) ) == 0 )
			production->m_percentComplete += step;
	}

	if ( !ra3FloatSum && production->m_paysAsBuilt && production->m_paid < production->m_cost )
	{
		Real next = totalProductionFrames > 0
			? INT_TO_REAL( production->m_framesUnderConstruction + 1 ) / INT_TO_REAL( totalProductionFrames ) * 100.0f : 100.0f;
		if ( next > 100.0f )
			next = 100.0f;
		Int due = (Int)ceilf( INT_TO_REAL( production->m_cost ) * next / 100.0f );
		if ( due > production->m_cost )
			due = production->m_cost;
		const Int step = due - production->m_paid;
		if ( step > 0 )
		{
			Money *money = player->getMoney();
			if ( money->countMoney() < (UnsignedInt)step )
				return UPDATE_SLEEP_NONE;
			money->withdraw( step, FALSE );
			production->m_paid += step;
		}
	}

	if ( !ra3FloatSum )
	{
		production->m_framesUnderConstruction++;
		production->m_percentComplete = INT_TO_REAL( production->m_framesUnderConstruction ) /
			INT_TO_REAL( totalProductionFrames ) * 100.0f;
	}

	if ( production->m_percentComplete >= 100.0f )
	{
		if ( production->m_type == PRODUCTION_UNIT )
		{
			CC3KWBodyFilterExtensions::syncMetaUnitDoorBuildModelCondition( us, production->m_objectToProduce );
			Object *creationBuilding = us;
			ExitInterface *exitInterface = creationBuilding->getObjectExitInterface();
			if ( exitInterface )
			{
				Int numberToTry = production->getProductionQuantityRemaining();
				for ( int i = 0; i < numberToTry; i++ )
				{
					ExitDoorType exitDoor = production->getExitDoor();
					if ( exitDoor == DOOR_NONE_AVAILABLE )
					{
						exitDoor = exitInterface->reserveDoorForExit( production->m_objectToProduce, nullptr );
						production->setExitDoor( exitDoor );
					}

					if ( exitDoor != DOOR_NONE_AVAILABLE )
					{
						DoorInfo *door = ( exitDoor >= 0 && exitDoor < DOOR_COUNT_MAX ) ? &m_doors[exitDoor] : nullptr;

						if ( d->m_numDoorAnimations > 0 && door != nullptr )
						{
							if ( door->m_doorOpenedFrame == 0 && door->m_doorWaitOpenFrame == 0 && door->m_doorClosedFrame == 0 )
							{
								door->m_doorOpenedFrame = now;
								m_setFlags.set( theOpeningFlags[exitDoor] );
								m_flagsDirty = TRUE;
							}
							else if ( door->m_doorWaitOpenFrame != 0 )
							{
								door->m_doorWaitOpenFrame = now;
							}
							else if ( door->m_doorClosedFrame != 0 )
							{
								door->m_doorWaitOpenFrame = now;

								m_clearFlags.set( theOpeningFlags[exitDoor], true );
								m_clearFlags.set( theClosingFlags[exitDoor], true );
								m_setFlags.set( theOpeningFlags[exitDoor], false );
								m_setFlags.set( theClosingFlags[exitDoor], false );

								m_setFlags.set( theWaitingOpenFlags[exitDoor] );
								m_flagsDirty = TRUE;
							}
						}

						if ( m_constructionCompleteFrame == 0 )
						{
							m_constructionCompleteFrame = now;
							m_setFlags.set( MODELCONDITION_CONSTRUCTION_COMPLETE );
							m_flagsDirty = TRUE;
						}

						if ( d->m_numDoorAnimations == 0 || door == nullptr || door->m_doorWaitOpenFrame != 0 )
						{
							Object *newObj = TheThingFactory->newObject( production->m_objectToProduce,
								creationBuilding->getControllingPlayer()->getDefaultTeam() );

							newObj->setProducer( creationBuilding );
							if ( RA3ObjectExtension::purchasePriceOn() )
							{
								const Int paidPrice = production->m_cost > 0
									? production->m_cost
									: production->m_objectToProduce->calcCostToBuild( creationBuilding->getControllingPlayer() );
								RA3ObjectExtension::setPurchasePrice(newObj, (Real)paidPrice );
							}
							if ( ra3SpawnProduceFadeOn() && d->m_newObjectFadeInFrames > 0 )
							{
								if ( Drawable *dr = newObj->getDrawable() )
									dr->fadeIn( d->m_newObjectFadeInFrames );
							}

							if ( ra3JustBuiltHeldOn() )
							{
								const Int held = (Int)( RA3GameObjectTemplate::of(newObj->getTemplate()).getJustBuiltTime() * 15.0f );
								if ( held > 0 )
								{
									RA3WeaponStatuses::setTimedCondition( newObj, MODELCONDITION_JUST_BUILT, now + held );
									newObj->setDisabledUntil( DISABLED_HELD, now + held );
								}
							}
							// (0x007BB46A) every new unit: a second of COMING_OUT_OF_FACTORY
							RA3WeaponStatuses::setTimedCondition( newObj, MODELCONDITION_COMING_OUT_OF_FACTORY, now + LOGICFRAMES_PER_SECOND );

							ra3GiveProduceXP( d, creationBuilding, RA3ObjectResourceInfo::of(production->m_objectToProduce).getBuildCost() );

							exitInterface->exitObjectViaDoor( newObj, exitDoor );

							if ( const RA3StancesBehavior *factoryStance = RA3StancesBehavior::of( creationBuilding ) )
								if ( RA3StancesBehavior *unitStance = RA3StancesBehavior::of( newObj ) )
									unitStance->setStance( factoryStance->currentStance() );

							for ( const std::pair<AsciiString, AsciiString> &give : d->m_giveUpgrades )
							{
								const RA3UpgradeTemplate *required = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( give.first ) : nullptr;
								const RA3UpgradeTemplate *provided = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( give.second ) : nullptr;
								if ( !required || !provided )
									continue;
								const Bool has = required->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER
									? RA3Player::of(creationBuilding->getControllingPlayer())->hasRA3UpgradeComplete( required )
									: RA3ObjectExtension::hasUpgrade(creationBuilding, required );
								if ( has && !RA3ObjectExtension::hasUpgrade(newObj, provided ) )
									RA3ObjectExtension::giveUpgrade(newObj, provided );
							}

							production->setExitDoor( DOOR_NONE_AVAILABLE );

							AudioEventRTS voiceCreate = *newObj->getTemplate()->getVoiceCreated();
							voiceCreate.setObjectID( newObj->getID() );
							TheAudio->addAudioEvent( &voiceCreate );

							creationBuilding->getControllingPlayer()->onUnitCreated( creationBuilding, newObj );

							for ( BehaviorModule **m = newObj->getBehaviorModules(); *m; ++m )
							{
								CreateModuleInterface *create = ( *m )->getCreate();
								if ( !create )
									continue;
								create->onBuildComplete();
							}
							RA3Scripts::notifyObjectReady( newObj );

							if ( production->getProductionQuantity() == production->getProductionQuantityRemaining() )
							{
								AudioEventRTS sound = *newObj->getTemplate()->getPerUnitSound( "VoiceCreate" );
								sound.setObjectID( newObj->getID() );
								TheAudio->addAudioEvent( &sound );
							}

							creationBuilding->getControllingPlayer()->getAcademyStats()->recordProduction( newObj, creationBuilding );
							production->oneProductionSuccessful();
						}
					}
				}

				if ( production->getProductionQuantityRemaining() == 0 )
				{
					removeFromProductionQueue( production );
					deleteInstance( production );
				}
			}
			else
			{
				DEBUG_CRASH( ( "Cannot create '%s', there is no ExitUpdate interface defined for producer object '%s'",
					production->m_objectToProduce->getName().str(),
					creationBuilding->getTemplate()->getName().str() ) );
				removeFromProductionQueue( production );
				deleteInstance( production );
			}
		}
		else if ( production->m_type == PRODUCTION_UPGRADE )
		{
			const RA3UpgradeTemplate *upgrade = production->m_ra3UpgradeToResearch;
			if ( upgrade == nullptr )
			{
				removeFromProductionQueue( production );
				deleteInstance( production );
				return UPDATE_SLEEP_NONE;
			}

			ra3GiveProduceXP( d, us, upgrade->calcCostToBuild( nullptr ) );
			player->getScoreKeeper()->addMoneySpent( upgrade->calcCostToBuild( player ) );

			TheScriptEngine->notifyOfCompletedUpgrade(
				us->getControllingPlayer()->getPlayerIndex(),
				upgrade->getUpgradeName(),
				us->getID() );

			const char *evaOld = CSE_LOGIC_ENV( "CSE_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD" );
			const Bool ra3EvaCompleteAlways = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!( evaOld != nullptr && evaOld[0] == '1' );
			if ( us->isLocallyViewed() && ( !upgrade->getDisplayName().isEmpty() || ra3EvaCompleteAlways ) )
			{
				if ( !upgrade->getDisplayName().isEmpty() )
				{
					UnicodeString msg;
					UnicodeString format = TheGameText->fetch( "UPGRADE:UpgradeComplete" );
					UnicodeString upgradeName = TheGameText->fetch( upgrade->getDisplayName().str() );
					msg.format( format.str(), upgradeName.str() );
					TheInGameUI->message( msg );
				}

				TheRadar->createEvent( us->getPosition(), RADAR_EVENT_UPGRADE );

				AudioEventRTS sound = *upgrade->getResearchCompleteSound();
				if ( TheAudio->isValidAudioEvent( &sound ) )
				{
					sound.setObjectID( us->getID() );
					TheAudio->addAudioEvent( &sound );
				}
				else if ( !upgrade->getResearchCompleteEvaEvent().isEmpty() && TheEva )
				{
					RA3Eva::get()->playRA3( upgrade->getResearchCompleteEvaEvent() );
				}
				else if ( TheEva )
				{
					TheEva->setShouldPlay( EVA_UpgradeComplete );
				}

				sound = *upgrade->getUnitSpecificSound();
				sound.setObjectID( us->getID() );
				TheAudio->addAudioEvent( &sound );
			}

			if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER )
			{
				RA3Player::of(player)->addRA3Upgrade( upgrade, RA3_UPGRADE_STATUS_COMPLETE );
				if ( RA3StorePurchasedUpgradeBehavior *spu = RA3StorePurchasedUpgradeBehavior::of( us ) )
					spu->recordPurchasedUpgrade( upgrade );
			}
			else
				RA3ObjectExtension::giveUpgrade(us, upgrade );

			if ( TheControlBar && TheInGameUI && TheInGameUI->getFirstSelectedDrawable() )
				TheControlBar->markUIDirty();

			removeFromProductionQueue( production );
			deleteInstance( production );
		}
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::cancelUpgradeOld( RA3ProductionEntry *production )
{
	DEBUG_ASSERTCRASH( production->getProductionType() == PRODUCTION_UPGRADE,
		( "RA3ProductionUpdate::cancelUpgrade - called with wrong production type" ) );

	Player *player = getObject()->getControllingPlayer();
	const RA3UpgradeTemplate *upgrade = production->m_ra3UpgradeToResearch;
	if ( upgrade == nullptr )
		return FALSE;

	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && RA3Player::of(player)->hasRA3UpgradeInProduction( upgrade ) == FALSE )
		return FALSE;

	Money *money = player->getMoney();
	if ( production->m_paysAsBuilt )
	{
		if ( production->m_paid > 0 )
			money->deposit( production->m_paid, TRUE, FALSE );
	}
	else
	{
		money->deposit( upgrade->calcCostToBuild( player ), TRUE, FALSE );
	}

	if ( TheGlobalData && TheGlobalData->m_ra3Only && TheEva && !getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		RA3Eva::get()->playRA3Upgrade( upgrade, "buildCancelled", player );

	removeFromProductionQueue( production );
	deleteInstance( production );

	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER )
		RA3Player::of(player)->removeRA3Upgrade( upgrade );

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::cancelUnitCreateOld( RA3ProductionEntry *production )
{
	DEBUG_ASSERTCRASH( production->getProductionType() == PRODUCTION_UNIT,
		( "RA3ProductionUpdate::cancelUnitCreate - called with wrong production type" ) );

	Player *player = getObject()->getControllingPlayer();

#if !RETAIL_COMPATIBLE_CRC
	if ( production->getProductionQuantityRemaining() < production->getProductionQuantity() )
		return FALSE;
#endif

	Money *money = player->getMoney();
	if ( production->m_paysAsBuilt )
	{
		if ( production->m_paid > 0 )
			money->deposit( production->m_paid, TRUE, FALSE );
	}
	else
	{
		money->deposit( production->m_objectToProduce->calcCostToBuild( player ), TRUE, FALSE );
	}

	if ( TheGlobalData->m_ra3Only && TheEva && !getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		RA3Eva::get()->playRA3Of( production->m_objectToProduce, "buildCancelled", player );

	removeFromProductionQueue( production );
	deleteInstance( production );

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::cancelAndRefundAllProductionOld()
{
	const Int productionLimit = 100;
	for ( Int i = 0; i < productionLimit && m_productionQueue; ++i )
	{
		RA3ProductionEntry *production = m_productionQueue;
		if ( production->getProductionType() == PRODUCTION_UNIT )
		{
			if ( !cancelUnitCreate( production ) )
			{
#if RETAIL_COMPATIBLE_CRC
				DEBUG_CRASH( ( "This code path cannot be reached" ) );
#endif
				removeFromProductionQueue( production );
				deleteInstance( production );
			}
		}
		else if ( production->getProductionType() == PRODUCTION_UPGRADE )
		{
			if ( !cancelUpgrade( production ) )
			{
#if RETAIL_COMPATIBLE_CRC
				return;
#else
				removeFromProductionQueue( production );
				deleteInstance( production );
#endif
			}
		}
		else
		{
			DEBUG_CRASH( ( "RA3ProductionUpdate::cancelAndRefundAllProduction - Unknown production type '%d'", production->getProductionType() ) );
			return;
		}
	}
}
