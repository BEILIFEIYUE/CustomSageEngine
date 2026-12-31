/*
**	RA3SpecialPowerModuleOld.inl -- the special power module as it was before 1.12's own (RA3SpecialPowerModule.cpp, which includes this):
**	CSE_RA3_SP_CHARGE_OLD=1, CSE_RA3_SP_FIRE_OLD=1, and Command & Conquer 3's games.
*/

void RA3SpecialPowerModule::constructOld()
{
#if RETAIL_COMPATIBLE_CRC
	m_availableOnFrame = 0;
#else
	m_availableOnFrame = 0xFFFFFFFF;
#endif
	if( !ra3SharedSyncOnCreation() && !getObject()->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
	{
		if ( getSpecialPowerTemplate() && getSpecialPowerTemplate()->isSharedNSync() == FALSE )
		{
			startPowerRecharge();

			if (startsReady())
				m_availableOnFrame = TheGameLogic->getFrame();
		}
	}

	const RA3SpecialPowerModuleData *md = getRA3SpecialPowerModuleData();
	if( md->m_startsPaused )
		pauseCountdown( TRUE );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::setReadyFrameOld( UnsignedInt frame )
{
	m_availableOnFrame = frame;
	if( getSpecialPowerTemplate() && getSpecialPowerTemplate()->ra3SharedSync() && getObject()->getControllingPlayer() )
	{
		if (RA3PlayerTechManager *ptm = RA3Player::techManagerOf(getObject()->getControllingPlayer()))
			ptm->expressSpecialPowerReadyFrame( getSpecialPowerTemplate(), frame );
	}
	m_pausedOnFrame = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::onSpecialPowerCreationOld()
{
	if( !ra3SharedSyncOnCreation() )
		startPowerRecharge();

	if ( getSpecialPowerTemplate() && getSpecialPowerTemplate()->isSharedNSync() )
	{
		Player *player = getObject()->getControllingPlayer();
		RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
		if ( ptm )
		{
			ptm->expressSpecialPowerReadyFrame( getSpecialPowerTemplate(), TheGameLogic->getFrame() );
			m_availableOnFrame = ptm->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
		}
	}

	const RA3SpecialPowerModuleData *md = getRA3SpecialPowerModuleData();
	if( md->m_startsPaused )
		pauseCountdown( TRUE );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::onPlayerTechUnlockedOld()
{
	onSpecialPowerCreation();
	if (TheGameLogic)
		setReadyFrame(TheGameLogic->getFrame());
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::isReadyOld() const
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if( TheGlobalData->m_specialPowerUsesDelay == FALSE )
		return TRUE;
#endif

	const Object *obj = getObject();
	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();

	if ( obj && modData && modData->m_specialPowerTemplate )
	{
		Player *player = getObject()->getControllingPlayer();
		RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
		if ( ptm )
		{
			if ( modData->m_specialPowerTemplate->ra3SharedSync() && ra3SharedBuiltOn() &&
			     !ptm->hasSharedPowerTimer( modData->m_specialPowerTemplate ) )
				return FALSE;
			if ( modData->m_specialPowerTemplate->ra3SharedSync() )
				return m_pausedCount == 0 && TheGameLogic->getFrame() >= ptm->getOrStartSpecialPowerReadyFrame( modData->m_specialPowerTemplate );
			if ( modData->m_specialPowerTemplate->isSharedNSync() )
				return (TheGameLogic->getFrame() >= ptm->getOrStartSpecialPowerReadyFrame( modData->m_specialPowerTemplate ));
		}
	}

	return (m_pausedCount == 0) && (TheGameLogic->getFrame() >= m_availableOnFrame);
}

//-------------------------------------------------------------------------------------------------
Real RA3SpecialPowerModule::getPercentReadyOld() const
{
	if( m_pausedCount > 0 && m_pausedPercent == 1.0f )
		return 0.99999f;

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if( TheGlobalData->m_specialPowerUsesDelay == FALSE )
		return 1.0f;
#endif

	if( isReady() )
		return 1.0f;

	if( m_pausedCount > 0 )
		return m_pausedPercent;

	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();
	if( modData->m_specialPowerTemplate == nullptr )
		return 0.0f;

	UnsignedInt readyFrame = m_availableOnFrame;

	const Object *obj = getObject();
	if ( obj )
	{
		Player *player = getObject()->getControllingPlayer();
		RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
		if ( ptm )
		{
			if ( modData->m_specialPowerTemplate->ra3SharedSync() && ra3SharedBuiltOn() &&
			     !ptm->hasSharedPowerTimer( modData->m_specialPowerTemplate ) )
				return 0.0f;
			if ( modData->m_specialPowerTemplate->ra3SharedSync() )
				readyFrame = ptm->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
			if ( modData->m_specialPowerTemplate->isSharedNSync() )
				readyFrame = ptm->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
		}
	}

	const UnsignedInt chargeFrames = m_chargeFrames ? m_chargeFrames : modData->m_specialPowerTemplate->getReloadTime();
	if (chargeFrames == 0)
		return 1.0f;
	Real percent = 1.0f - ((readyFrame - TheGameLogic->getFrame()) / (Real)chargeFrames);
	return percent;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::startPowerRechargeOld()
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if( TheGlobalData->m_specialPowerUsesDelay == FALSE )
		return;
#endif

	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();
	if( modData->m_specialPowerTemplate == nullptr )
	{
		DEBUG_CRASH(("special power not found"));
		return;
	}

	Object *obj = getObject();
	if (!obj)
		return;

	Player *player = getObject()->getControllingPlayer();
	RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;

	if ( modData->m_specialPowerTemplate->ra3SharedSync() )
	{
		if (!player || !ptm)
			return;
		Int frames = ra3ReloadFrames();
		if (modData->m_specialPowerTemplate->ra3RespectRechargeDiscount() && RA3Pathfinder::ra3Rules4Game() &&
			!(CSE_LOGIC_ENV("CSE_RAU_BEHAVIORS_XSD_OLD") && CSE_LOGIC_ENV("CSE_RAU_BEHAVIORS_XSD_OLD")[0] == '1'))
		{
			Real scale = RA3Player::of(player)->isRA3RedAlert() ? RA3Player::of(player)->getRA3RedAlertModifier(SageAttributeModifierPool::RECHARGE_TIME) : 1.0f;
			if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
				scale *= pool->multiplier(SageAttributeModifierPool::RECHARGE_TIME);
			if (scale != 1.0f)
				frames = (Int)(scale * (Real)frames);
		}
		const UnsignedInt reload = (UnsignedInt)( frames > 1 ? frames : 1 );
		ptm->expressSpecialPowerReadyFrame( modData->m_specialPowerTemplate, TheGameLogic->getFrame() + reload );
		m_chargeFrames = reload != modData->m_specialPowerTemplate->getReloadTime() ? reload : 0;
		return;
	}
	if ( modData->m_specialPowerTemplate->isSharedNSync() )
	{
		if (!ptm)
			return;
		ptm->resetOrStartSpecialPowerReadyFrame( modData->m_specialPowerTemplate );
	}
	else
	{
		UnsignedInt reload = getSpecialPowerTemplate()->getReloadTime();
		if (TheGlobalData->m_ra3Only)
		{
			Real scale = (player && RA3Player::of(player)->isRA3RedAlert()) ? RA3Player::of(player)->getRA3RedAlertModifier(SageAttributeModifierPool::RECHARGE_TIME) : 1.0f;
			if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
				scale *= pool->multiplier(SageAttributeModifierPool::RECHARGE_TIME);
			if (scale != 1.0f)
				reload = (UnsignedInt)REAL_TO_INT_CEIL(reload * scale);
			if (ra3ReloadTruncOn(modData->m_specialPowerTemplate))
			{
				Int frames = (Int)(modData->m_specialPowerTemplate->getRA3ReloadSeconds() * 15.0f);
				if (scale != 1.0f)
				{
					const Int scaled = (Int)(scale * (Real)frames);
					frames = scaled > 1 ? scaled : 1;
				}
				reload = (UnsignedInt)frames;
			}
			m_chargeFrames = scale != 1.0f || reload != getSpecialPowerTemplate()->getReloadTime() ? reload : 0;
		}
		m_availableOnFrame = TheGameLogic->getFrame() + reload;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::initiateIntentToDoSpecialPowerOld( const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions )
{
	Bool valid = false;
	if( AIUpdateInterface *ra3Ai = getObject()->getAI() )
		RA3AIUpdateInterface::fromAI(ra3Ai)->ra3AbilityDropsKeptPath();
	for( BehaviorModule **u = getObject()->getBehaviorModules(); *u; ++u )
	{
		RA3SpecialPowerUpdateInterface *spu = dynamic_cast<RA3SpecialPowerUpdateInterface *>(*u);
		if( spu )
		{
			if( isModuleForPower( getRA3SpecialPowerModuleData()->m_specialPowerTemplate ) )
			{
				if( spu->doesSpecialPowerUpdatePassScienceTest() )
				{
					if( spu->initiateIntentToDoSpecialPower( getRA3SpecialPowerModuleData()->m_specialPowerTemplate, targetObj, targetPos, way, commandOptions ) )
					{
						valid = true;
						break;
					}
				}
			}
		}
	}

#if RETAIL_COMPATIBLE_CRC
	if (m_availableOnFrame == 0xFFFFFFFF)
	{
		DEBUG_ASSERTCRASH(!valid, ("Using MissileLauncherBuildingUpdate escape path when valid is set to true"));
		return false;
	}
#endif

	if( !valid && getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
	{
		DEBUG_CRASH(( "Object does not contain a special power module to execute.  Did you forget to add it to the object INI?" ));
	}

	return valid;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::triggerSpecialPowerOld( const Coord3D *location, Bool recharge )
{
	aboutToDoSpecialPower( location );

	if (TheGlobalData->m_ra3Only)
		if (const UnsignedInt fx = ra3LookupFX(getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate))
		{
			const Bool turnOld = CSE_LOGIC_ENV("CSE_RA3_TRIGGERFX_TURN_OLD") && CSE_LOGIC_ENV("CSE_RA3_TRIGGERFX_TURN_OLD")[0] == '1';
			SageFXListStore::playFXListById(fx, location ? location : getObject()->getPosition(), turnOld ? nullptr : getObject()->getTransformMatrix(),
			                               getObject(), nullptr, nullptr);
		}

	const Int money = getRA3SpecialPowerModuleData()->m_specialPowerTemplate->getRA3Money();
	if (money != 0 && getObject()->getControllingPlayer())
	{
		Money *purse = getObject()->getControllingPlayer()->getMoney();
		if (money < 0)
			purse->withdraw((UnsignedInt)-money);
		else
			purse->deposit((UnsignedInt)money);
	}

	const AsciiString &selfModifier = getRA3SpecialPowerModuleData()->m_selfAttributeModifier;
	if (selfModifier.isNotEmpty())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(getObject()))
			pool->add(selfModifier);

	if (getRA3SpecialPowerModuleData()->m_idleWhenStarting && RA3WeaponEffectNugget::powerNuggetOn())
		if (AIUpdateInterface *ai = getObject()->getAI())
		{
			if (RA3WeaponEffectNugget::nuggetLog())
				fprintf(stderr, "[nugget] frame %u power %s: %s %u told to idle (IdleWhenStartingPower)\n", TheGameLogic->getFrame(),
						getRA3SpecialPowerModuleData()->m_specialPowerTemplate ? getRA3SpecialPowerModuleData()->m_specialPowerTemplate->getName().str() : "?",
						getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID());
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
		}

	const RA3SpecialPowerModuleData *md = getRA3SpecialPowerModuleData();

	const char *laserOrdOld = CSE_LOGIC_ENV("CSE_RA3_LASER_TARGET_BONE_ORDERING_OLD");
	const Bool spTimedMcOn = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(laserOrdOld != nullptr && laserOrdOld[0] == '1');
	if (spTimedMcOn && md->m_setModelConditionTime > 0 && md->m_setModelCondition.isNotEmpty())
		if (Drawable *draw = getObject()->getDrawable())
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(md->m_setModelCondition.str());
			if (bit >= 0)
				RA3DrawableExtension::setTimedModelCondition(draw, (ModelConditionFlagType)bit, TheGameLogic->getFrame() + md->m_setModelConditionTime);
		}

	if (md->m_areaModifier.isNotEmpty() && md->m_areaModifierRange > 0.0f)
	{
		const Bool ra3Filter = ra3AreaFilterOn() && md->m_areaModifierFilter.isSet();
		Bool allies = FALSE, enemies = FALSE, neutral = FALSE;
		for (const AsciiString &a : md->m_areaModifierAffects)
		{
			allies |= a.compareNoCase("ALLIES") == 0;
			enemies |= a.compareNoCase("ENEMIES") == 0;
			neutral |= a.compareNoCase("NEUTRAL") == 0;
		}
		const Coord3D *at = location ? location : getObject()->getPosition();
		const char *distOld = CSE_LOGIC_ENV("CSE_RA3_SP_FILTER_DISTTYPE_OLD");
		const Bool useDistType = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(distOld && distOld[0] == '1');
		const DistanceCalculationType distType = (useDistType && md->m_objectFilterDistType == 1)
			? FROM_BOUNDINGSPHERE_2D : FROM_CENTER_2D;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(at, md->m_areaModifierRange, distType);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == getObject() || o->isEffectivelyDead())
				continue;
			if (ra3Filter)
			{
				if (!md->m_areaModifierFilter.matches(o, getObject()) ||
					(o->testStatus(OBJECT_STATUS_STEALTHED) && !o->testStatus(OBJECT_STATUS_DETECTED)))
					continue;
				if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o))
					pool->add(md->m_areaModifier);
				continue;
			}
			const Relationship r = getObject()->getRelationship(o);
			if ((r == ALLIES && allies) || (r == ENEMIES && enemies) || (r == NEUTRAL && neutral))
				if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o))
					pool->add(md->m_areaModifier);
		}
	}

	onTriggerSpecialPower(location);
	if (CC3SpawnHordeMemberSpecialPower::templateRechargesAllObjectPowers(md->m_specialPowerTemplate))
		CC3SpawnHordeMemberSpecialPower::rechargeAllObjectPowers(getObject());

	createViewObject(location);
	if (recharge)
		startPowerRecharge();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::createViewObject( const Coord3D *location )
{
	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();
	const RA3SpecialPowerTemplate *powerTemplate = modData ? modData->m_specialPowerTemplate : nullptr;
	if( modData == nullptr || powerTemplate == nullptr )
		return;

	Real visionRange = powerTemplate->getViewObjectRange();
	UnsignedInt visionDuration = powerTemplate->getViewObjectDuration();
	if( visionRange == 0 || visionDuration == 0 )
		return;

	AsciiString objectName = TheGlobalData->m_specialPowerViewObjectName;
	if( objectName.isEmpty() )
		return;

	const ThingTemplate *viewObjectTemplate = TheThingFactory->findTemplate( objectName );
	if( viewObjectTemplate == nullptr )
		return;

	Object *viewObject = TheThingFactory->newObject( viewObjectTemplate, getObject()->getControllingPlayer()->getDefaultTeam() );
	if( viewObject == nullptr )
		return;

	viewObject->setPosition( location );
	viewObject->setShroudClearingRange( visionRange );

	static NameKeyType key_DeletionUpdate = NAMEKEY("DeletionUpdate");
	DeletionUpdate *dup = (DeletionUpdate *)viewObject->findUpdateModule(key_DeletionUpdate);
	if( dup )
		dup->setLifetimeRange( visionDuration, visionDuration );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::aboutToDoSpecialPower( const Coord3D *location )
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::notifySpecialPowerTriggered(getObject()->getControllingPlayer(),
			getRA3SpecialPowerModuleData()->m_specialPowerTemplate->getName(), getObject()->getID(), location);

	Player *localPlayer = rts::getObservedOrLocalPlayer();
	Relationship relationship = localPlayer->getRelationship(getObject()->getTeam());

	if (TheGlobalData->m_ra3Only && TheEva)
	{
		const RA3SpecialPowerTemplate *spt = getRA3SpecialPowerModuleData()->m_specialPowerTemplate;
		const Int toWhom = localPlayer == getObject()->getControllingPlayer() ? 0 : relationship == ALLIES ? 1 : relationship == ENEMIES ? 2 : -1;
		if (spt && toWhom >= 0)
			RA3Eva::get()->playRA3(spt->getRA3EvaInitiate(toWhom));
		if (spt && toWhom == 0)
			RA3Eva::get()->playRA3(spt->getRA3EvaSuccess());
	}

	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();

	AudioEventRTS audioEvent = *modData->m_specialPowerTemplate->getInitiateSound();
	if (TheGlobalData->m_ra3Only)
		if (const AudioEventRTS *named = getNamedVoice(ra3ClickVoiceOn() ? 4 : 0))
			audioEvent = *named;
	audioEvent.setObjectID(getObject()->getID());
	TheAudio->addAudioEvent( &audioEvent );

	if( location )
	{
		AudioEventRTS soundAtLocation = *modData->m_specialPowerTemplate->getInitiateAtTargetSound();
		soundAtLocation.setPosition( location );
		soundAtLocation.setPlayerIndex(getObject()->getControllingPlayer()->getPlayerIndex());
		TheAudio->addAudioEvent( &soundAtLocation );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::isBlockedByDisabled() const
{
	const Object *obj = getObject();
	if (!obj->isDisabled())
		return FALSE;
	if (TheGlobalData->m_ra3Only)
	{
		DisabledMaskType flags = obj->getDisabledFlags();
		flags.set(DISABLED_HELD, 0);
		return flags.any();
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3SharedSourceUsableOld() const
{
	const Object *obj = getObject();
	return obj != nullptr && !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->getDisabledFlags().any() &&
	       !obj->testStatus( OBJECT_STATUS_SOLD ) && ra3ConditionsAllow( nullptr );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::chargeOnBuiltOld( Object *obj )
{
	if( obj == nullptr || !ra3BuiltChargeOn() )
		return;
	static const Bool log = getenv( "CSE_RA3_BUILT_POWER_LOG" ) != nullptr && getenv( "CSE_RA3_BUILT_POWER_LOG" )[0] == '1';
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		RA3SpecialPowerModule *spm = fromBehavior( *m );
		const RA3SpecialPowerTemplate *sp = spm != nullptr ? spm->getSpecialPowerTemplate() : nullptr;
		if( sp != nullptr && sp->ra3SharedSync() && ra3SharedBuiltOn() )
		{
			Player *ra3Player = obj->getControllingPlayer();
			RA3PlayerTechManager *ptm = ra3Player ? RA3Player::techManagerOf(ra3Player) : nullptr;
			if( ptm != nullptr && !ptm->hasSharedPowerTimer( sp ) )
			{
				const Int ra3Frames = spm->ra3ReloadFrames();
				ptm->expressSpecialPowerReadyFrame( sp, TheGameLogic->getFrame() +
					( spm->startsReady() ? 0u : (UnsignedInt)( ra3Frames > 1 ? ra3Frames : 1 ) ) );
				if( ra3SharedTimerLog() )
					fprintf( stderr, "[sharedtimer] f%u player %d %s: made at the finish of %u %s, ready %u\n", TheGameLogic->getFrame(),
						(int)ra3Player->getPlayerIndex(), sp->getName().str(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
						spm->getReadyFrame() );
			}
			continue;
		}
		if( sp == nullptr || sp->ra3SharedSync() || sp->isSharedNSync() )
			continue;
		spm->startPowerRecharge();
		if( spm->startsReady() )
			spm->m_availableOnFrame = TheGameLogic->getFrame();
		if( log )
			fprintf( stderr, "[builtpower] f%u %u %s: %s charged from its finish, ready %u (reload %u)\n", TheGameLogic->getFrame(),
				(unsigned)obj->getID(), obj->getTemplate()->getName().str(), sp->getName().str(), spm->getReadyFrame(),
				(unsigned)sp->getReloadTime() );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::doSpecialPowerOld( UnsignedInt commandOptions )
{
	const Bool byScript = ra3FiredByScript( commandOptions );
	if (!byScript && ra3GateBlocks())
		return;
	if (ra3SPHeldWhileLeaving( getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, nullptr, nullptr, INVALID_ANGLE, commandOptions ))
		return;
	if (!byScript && (m_pausedCount > 0 || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )))
		return;

	initiateIntentToDoSpecialPowerOld( nullptr, nullptr, nullptr, commandOptions );

	if( !getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		triggerSpecialPower( nullptr );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::doSpecialPowerAtObjectOld( Object *obj, UnsignedInt commandOptions )
{
	const Bool byScript = ra3FiredByScript( commandOptions );
	if (!obj || (!byScript && ra3GateBlocks()))
		return;
	if (ra3SPHeldWhileLeaving( getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, obj, nullptr, INVALID_ANGLE, commandOptions ))
		return;
	if (!byScript && (m_pausedCount > 0 || !ra3CanAfford() || !ra3ConditionsAllow( obj ) ||
		RA3SpecialPowerRestrictionInterface::anyRestrictsLocation( getRA3SpecialPowerModuleData()->m_specialPowerTemplate, *obj->getPosition() )))
		return;

	if (TheGlobalData->m_ra3Only)
		RA3AI::noticePower(getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, obj->getPosition());

	initiateIntentToDoSpecialPowerOld( obj, nullptr, nullptr, commandOptions );

	if( !getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		triggerSpecialPower( obj->getPosition() );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::doSpecialPowerAtLocationOld( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const Bool byScript = ra3FiredByScript( commandOptions );
	if (loc == nullptr || (!byScript && ra3GateBlocks()))
		return;
	if (ra3SPHeldWhileLeaving( getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, nullptr, loc, angle, commandOptions ))
		return;
	if (!byScript && (m_pausedCount > 0 || !ra3CanAfford() || !ra3ConditionsAllow( nullptr ) ||
		RA3SpecialPowerRestrictionInterface::anyRestrictsLocation( getRA3SpecialPowerModuleData()->m_specialPowerTemplate, *loc )))
		return;

	if (TheGlobalData->m_ra3Only)
		RA3AI::noticePower(getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, loc);

	RA3SpecialAbilityUpdate::s_orderAngle = angle;
	initiateIntentToDoSpecialPowerOld( nullptr, loc, nullptr, commandOptions );
	RA3SpecialAbilityUpdate::s_orderAngle = INVALID_ANGLE;

#if RETAIL_COMPATIBLE_CRC
	if (m_availableOnFrame == 0xFFFFFFFF)
		return;
#endif

	if( !getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		triggerSpecialPower( loc );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::doSpecialPowerUsingWaypoints( const Waypoint *way, UnsignedInt commandOptions )
{
	if (m_pausedCount > 0 || ra3GateBlocks() || !ra3CanAfford() || !ra3ConditionsAllow( nullptr ))
		return;

	initiateIntentToDoSpecialPowerOld( nullptr, nullptr, way, commandOptions );

	if( !getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		triggerSpecialPower( nullptr );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::doSpecialPowerAtPointsOld( const Coord3D *points, Int count, UnsignedInt commandOptions )
{
	for( Int i = 0; points != nullptr && i < count; ++i )
		doSpecialPowerAtLocation( &points[i], INVALID_ANGLE, commandOptions );
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3ReloadTruncOn( const RA3SpecialPowerTemplate *sp )
{
	return sp != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && sp->getRA3ReloadSeconds() >= 0.0f &&
		   !ra3SptOld( CSE_LOGIC_ENV( "CSE_RA3_SP_RELOAD_TRUNC_OLD" ) );
}

//-------------------------------------------------------------------------------------------------
Int RA3SpecialPowerModule::ra3ReloadFrames() const
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if (!sp)
		return 0;
	return ra3ReloadTruncOn( sp ) ? (Int)( sp->getRA3ReloadSeconds() * 15.0f ) : (Int)sp->getReloadTime();
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3SharedSyncOnCreation()
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if( sp == nullptr || !sp->ra3SharedSync() )
		return FALSE;
	if( ra3SharedBuiltOn() && getObject()->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		return TRUE;
	Player *player = getObject()->getControllingPlayer();
	RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
	if( ptm != nullptr && !ptm->hasSharedPowerTimer( sp ) )
	{
		Int frames = ra3ReloadFrames();
		if( sp->ra3RespectRechargeDiscount() )
		{
			Real scale = RA3Player::of(player)->isRA3RedAlert() ? RA3Player::of(player)->getRA3RedAlertModifier( SageAttributeModifierPool::RECHARGE_TIME ) : 1.0f;
			if( const SageAttributeModifierPool *pool = SageAttributeModifierPool::of( getObject() ) )
				scale *= pool->multiplier( SageAttributeModifierPool::RECHARGE_TIME );
			if( scale != 1.0f )
				frames = (Int)( scale * (Real)frames );
		}
		ptm->expressSpecialPowerReadyFrame( sp, TheGameLogic->getFrame() + ( startsReady() ? 0u : (UnsignedInt)( frames > 1 ? frames : 1 ) ) );
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3SpecialPowerModule::getReadyFrameOld() const
{
	if ( getSpecialPowerTemplate() && ( getSpecialPowerTemplate()->isSharedNSync() || getSpecialPowerTemplate()->ra3SharedSync() ) )
	{
		const Object *obj = getObject();
		if ( obj )
		{
			Player *player = getObject()->getControllingPlayer();
			RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
			if ( ptm && getSpecialPowerTemplate()->ra3SharedSync() && ra3SharedBuiltOn() &&
			     !ptm->hasSharedPowerTimer( getSpecialPowerTemplate() ) )
			{
				const Int ra3Frames = ra3ReloadFrames();
				return TheGameLogic->getFrame() + (UnsignedInt)( ra3Frames > 1 ? ra3Frames : 1 );
			}
			if ( ptm )
				return ptm->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
		}
	}

	if (m_pausedCount > 0 || isBlockedByDisabled())
	{
		Int pausedFrames = TheGameLogic->getFrame() - m_pausedOnFrame;
		return m_availableOnFrame + pausedFrames;
	}
	return m_availableOnFrame;
}
