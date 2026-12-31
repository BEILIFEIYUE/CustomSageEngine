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

// RA3JetAIUpdateOld.inl -- what a jet's AI does besides its machine in Zero Hour's way: Command & Conquer 3's and Kane's Wrath's, and Red
// Alert 3's with CSE_RA3_JET_UPDATE_OLD=1 / CSE_RA3_JET_AIRFIELD_OLD=1

//-------------------------------------------------------------------------------------------------
class PartitionFilterHasParkingPlace : public PartitionFilter
{
private:
	ObjectID m_id;
public:
	PartitionFilterHasParkingPlace(ObjectID id) : m_id(id) { }
protected:
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterHasParkingPlace"; }
#endif
	virtual Bool allow(Object *objOther) override
	{
		ParkingPlaceBehaviorInterface* pp = getPP(objOther->getID());
		if (pp != nullptr && pp->reserveSpace(m_id, 0.0f, nullptr))
			return true;
		return false;
	}
};

//-------------------------------------------------------------------------------------------------
static Object* findSuitableAirfield(Object* jet)
{
	PartitionFilterAcceptByKindOf					filterKind(MAKE_KINDOF_MASK(KINDOF_FS_AIRFIELD), KINDOFMASK_NONE);
	PartitionFilterRejectByObjectStatus		filterStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNDER_CONSTRUCTION ), OBJECT_STATUS_MASK_NONE );
	PartitionFilterRejectByObjectStatus		filterStatusTwo( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_SOLD ), OBJECT_STATUS_MASK_NONE ); // Independent to make it an OR
	PartitionFilterRelationship						filterTeam(jet, PartitionFilterRelationship::ALLOW_ALLIES);
	PartitionFilterAlive									filterAlive;
	PartitionFilterSameMapStatus					filterMapStatus(jet);
	PartitionFilterHasParkingPlace				filterPP(jet->getID());

	PartitionFilter *filters[16];
	Int numFilters = 0;
	filters[numFilters++] = &filterKind;
	filters[numFilters++] = &filterStatus;
	filters[numFilters++] = &filterStatusTwo;
	filters[numFilters++] = &filterTeam;
	filters[numFilters++] = &filterAlive;
	filters[numFilters++] = &filterPP;
	filters[numFilters++] = &filterMapStatus;
	filters[numFilters] = nullptr;

	return ThePartitionManager->getClosestObject( jet, HUGE_DIST, FROM_CENTER_2D, filters );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E148 12-05, the launch-point and garrison package B: JET_ATTACKLOCO; R45B-10, r44_result_B-cont 8-2: Red
/// Alert 3's RA3JetAIUpdate has AIUpdateInterface's table slot for slot, no attack locomotor, E2) whether an attack leaves the
/// locomotor set alone (ours took AttackLocomotorType, default NORMAL, every frame of an attack: the Sea-wing's water
/// locomotor in the air, AIR2-4). CSE_RA3_JET_ATTACKLOCO_OLD=1: as before
static Bool ra3JetAttackLocoOff()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_JET_ATTACKLOCO_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Object *RA3JetAIUpdate::ra3AirfieldOld()
{
	Object *jet = getObject();
	Object *airfield = nullptr;
	if ( getPP( jet->getProducerID(), &airfield ) != nullptr && airfield != nullptr )
		return airfield;
	jet->setProducer( nullptr );
	airfield = findSuitableAirfield( jet );
	if ( airfield == nullptr || getPP( airfield->getID() ) == nullptr )
		return nullptr;
	jet->setProducer( airfield );
	return airfield;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3JetAIUpdate::updateOld()
{
	// CustomSageEngine (rules 4, E168 12-06, FIRSTMODULE; 722700 / 7AF220) not its object's AI (the Sea-wing on the water): asleep, its machine as
	// it is. An object with one AI module: never
	if (getObject()->getAI() != this && getObject()->getAI() != nullptr)
		return UPDATE_SLEEP_FOREVER;
	const RA3JetAIUpdateModuleData* d = getRA3JetAIUpdateModuleData();

	getProducerLocation();
	ra3BornRiseStep();	// (S-E2b W-3d) a drone its master made: its rise at birth, a frame of it

	Object* jet = getObject();

	ParkingPlaceBehaviorInterface* pp = getPP(getObject()->getProducerID());

	// If idle & out of ammo, return
	// have to call our parent's isIdle, because we override it to never return true
	// when we have a pending command...
	UnsignedInt now = TheGameLogic->getFrame();

	// (R10.11) CSE_RA3_PARKLOG=1: a parked one's facing when it changes, and its state
	{
		static const Bool parkLog = getenv("CSE_RA3_PARKLOG") != nullptr;
		if (parkLog && pp && !getFlag(ALLOW_AIR_LOCO))
		{
			static std::map<ObjectID, Real> lastOrient;
			Real &last = lastOrient[jet->getID()];
			if (fabs(last - jet->getOrientation()) > 0.01f)
			{
				fprintf(stderr, "[park] %u %s %u: on the ground, orient %.1f, state %u\n", now, jet->getTemplate()->getName().str(),
				        (unsigned)jet->getID(), jet->getOrientation() * 180 / PI, (unsigned)getStateMachine()->getCurrentStateID());
				last = jet->getOrientation();
			}
		}
	}

	// CustomSageEngine (Red Alert 3, R6.6): made to attack (the carrier's drones: their weapons are there now)
	if (m_ra3AttackPending)
	{
		m_ra3AttackPending = FALSE;
		Object* victim = TheGameLogic->findObjectByID(m_ra3AttackVictim);
		if (victim && !victim->isEffectivelyDead())
			aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, m_ra3AttackSource);
		else
			aiAttackPosition(&m_ra3AttackPos, NO_MAX_SHOTS_LIMIT, m_ra3AttackSource);
	}
	// CustomSageEngine (Red Alert 3, R6.6): made to come back to its source (the carrier's drones); (rules 4, F10, round 24 B C1)
	// not when its machine does it (mode 14's native 54, RA3ReturnToSourceState)
	const SageMachine* ra3Machine = dynamic_cast<const SageMachine*>(getStateMachine());
	if (m_ra3ReturnTo != INVALID_ID && !(ra3Machine && ra3Machine->getMode() == 14 && SageFsm::nativeRow(getObject(), 54)) &&
	    ra3UpdateReturnToSource())
		return UPDATE_SLEEP_NONE;
	// (rules 4, F10; round 24 B, airfield 71 / 72) Red Alert 3's machine: empty with nowhere to land it waits in 8 (54
	// fails without an airfield, 81EE40: 8 -> 54 -> 8 ...); its OutOfAmmoDamagePerSecond hurts it there, as Generals'
	// RA3JetCirclingDeadAirfieldState does (where the original does it is not in the exports: a stand-in)
	// (that is 845ED0, the player's: RA3ParkingPlaceBehavior::wearAircraftWithoutSpots)
	if (ra3Machine && !ra3Landing112(CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_WEAR_OLD")) &&
		SageFsm::nativeRow(getObject(), 54) && getStateMachine()->getCurrentStateID() == 8 &&
	    isOutOfSpecialReloadAmmo() && d->m_outOfAmmoDamagePerSecond > 0)
	{
		Object* jet = getObject();
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = DEATH_NORMAL;
		damageInfo.in.m_sourceID = INVALID_ID;
		damageInfo.in.m_amount = d->m_outOfAmmoDamagePerSecond * SECONDS_PER_LOGICFRAME_REAL * jet->getBodyModule()->getMaxHealth();
		jet->attemptDamage( &damageInfo );
	}

	// CustomSageEngine (Red Alert 3, R6.6): a transport helicopter with nothing to do lands where it is while passengers want to
	// get in or out, and flies again when none do
	if (d->m_ra3TransportHelicopter && RA3AIUpdateInterface::isIdle() && !getFlag(HAS_PENDING_COMMAND) &&
	    !getFlag(TAKEOFF_IN_PROGRESS) && !getFlag(LANDING_IN_PROGRESS))
	{
		const ContainModuleInterface* contain = jet->getContain();
		// (68 fetches those who want in: 796E70 -> 75; what is left here is one told to get out by itself)
		const RA3OpenContain *open = dynamic_cast<const RA3OpenContain *>(contain);
		const Bool fetched = open != nullptr && open->hasObjectsWantingToEnter() && ra3Machine != nullptr &&
			ra3Machine->isNative(RA3States::PREPARE_FOR_BOARDING) && ra3Landing112(CSE_LOGIC_ENV("CSE_RA3_HELI_BOARD68_OLD"));
		// (802450, E1) nobody waits for the ground to get out: he is put on it. CSE_RA3_EXIT_BELOW_OLD=1: it lands for him
		const Bool outBelow = ra3Machine != nullptr && ra3Landing112(CSE_LOGIC_ENV("CSE_RA3_EXIT_BELOW_OLD"));
		const Bool waiting = contain && !fetched && (outBelow ? open != nullptr && open->hasObjectsWantingToEnter() : contain->hasObjectsWantingToEnterOrExit());
		if (waiting && getFlag(ALLOW_AIR_LOCO))
		{
			setLastCommandSource( CMD_FROM_AI );
			getStateMachine()->setState( RA3_LAND_HERE );
		}
		else if (!waiting && m_ra3LandedHere)
		{
			friend_setAllowAirLoco(true);
			chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		}
	}
	// (not while 28 or 68 has it down: only 1002 puts FLYING on, 8006A0 / 8007F0, E1)
	const StateID ra3Root = ra3Machine != nullptr ? ra3Machine->getCurrentStateID() : (StateID)INVALID_STATE_ID;
	const Bool ra3HeldLow = ra3Machine != nullptr && (ra3Root == RA3States::PREPARE_FOR_BOARDING || ra3Root == RA3States::MOVE_AND_EVACUATE) &&
		ra3Machine->isNative(ra3Root);
	// (8006A0 and 8007F0 put FLYING on, 800350 takes it off, nothing else, E1): not by its height. CSE_RA3_FLYING_1002_OLD=1: as before
	if (RA3Pathfinder::ra3Rules4Game() && !m_ra3Flying && !m_ra3LandedHere && !ra3HeldLow &&
	    !(ra3Machine != nullptr && ra3Landing112(CSE_LOGIC_ENV("CSE_RA3_FLYING_1002_OLD"))) &&
	    !getFlag(TAKEOFF_IN_PROGRESS) && !getFlag(LANDING_IN_PROGRESS) &&
	    getFlag(ALLOW_AIR_LOCO) && jet->isSignificantlyAboveTerrain() &&
	    !(CSE_LOGIC_ENV("CSE_RA3_LOCO_BATCH2_OLD") && CSE_LOGIC_ENV("CSE_RA3_LOCO_BATCH2_OLD")[0] == '1') &&
	    !(CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD")[0] == '1'))
	{
		ra3SetFlying(TRUE);
	}

	// (7D9F10 and 7A9870, E1: 1.12's update has none of what follows) the way home without ammunition is the machine's own, the condition
	// 7F2540 -> 54 of its rows: every weapon empty and none that loads by itself. CSE_RA3_AIR_RELOAD_RETURN_OLD=1: Zero Hour's too (any
	// weapon that loads at the base empty; its order kept for afterwards; ReturnForAmmoLocomotorType, a set 1.12 has not)
	const Bool ra3Native = ra3Machine != nullptr && SageFsm::nativeRow(getObject(), 54);
	const Bool ra3ReloadByMachine = ra3Native && ra3Landing112(CSE_LOGIC_ENV("CSE_RA3_AIR_RELOAD_RETURN_OLD"));
	// one without a parking place of its own (KindOf 72) does not stand at the airfield to be healed and sent up again
	const Bool ra3NoPadVisit = ra3Native && ra3Landing112(CSE_LOGIC_ENV("CSE_RA3_HELI_PADLAND_OLD"));

	// srj sez: not 100% sure on this. calling RELOAD_AMMO "idle" allows us to get healed while reloading,
	// but might have other side effects we didn't want. if this does prove to cause a bug, be sure
	// that jets (and ESPECIALLY comanches) are still getting healed at airfields.
	if (RA3AIUpdateInterface::isIdle() || getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() ) == RELOAD_AMMO)	// (F10)
	{
		if (pp != nullptr)
		{
			if (!getFlag(ALLOW_AIR_LOCO) &&
					!getFlag(HAS_PENDING_COMMAND) && !m_ra3LandedHere && !ra3NoPadVisit &&
						jet->isKindOf(KINDOF_PRODUCED_AT_HELIPAD) &&
						jet->getBodyModule()->getHealth() == jet->getBodyModule()->getMaxHealth())
			{
				// we're completely healed, so take off again
				pp->setHealee(jet, false);
				friend_setAllowAirLoco(true);
				getStateMachine()->clear();
				setLastCommandSource( CMD_FROM_AI );
				getStateMachine()->setState( TAKING_OFF_AWAIT_CLEARANCE );

#if !RETAIL_COMPATIBLE_CRC
				// TheSuperHackers @bugfix arcticdolphin 02/03/2026 Move healed helicopter to rally point if present.
				if (Object *airfield = TheGameLogic->findObjectByID( jet->getProducerID() ))
				{
					if (ExitInterface *exitInterface = airfield->getObjectExitInterface())
					{
						if (const Coord3D *rallyPoint = exitInterface->getRallyPoint())
						{
							aiMoveToPosition( rallyPoint, CMD_FROM_AI );
						}
					}
				}
#endif
			}
			else
			{
				pp->setHealee(jet, !getFlag(ALLOW_AIR_LOCO));
			}
		}

		// note that we might still have weapons with ammo, but still be forced to return to reload.
		if (!ra3ReloadByMachine && isOutOfSpecialReloadAmmo() && getFlag(ALLOW_AIR_LOCO))
		{
			m_returnToBaseFrame = 0;

			setFlag(USE_SPECIAL_RETURN_LOCO, true);
			setLastCommandSource( CMD_FROM_AI );
			getStateMachine()->setState(RETURNING_FOR_LANDING);
		}
		else if (getFlag(HAS_PENDING_COMMAND) &&
			// srj sez: if we are reloading ammo, wait will we are done before processing the pending command.
			getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() ) != RELOAD_AMMO)	// (F10)
		{
			m_returnToBaseFrame = 0;

			AICommandParms parms(AICMD_MOVE_TO_POSITION, CMD_FROM_AI);	// values don't matter, will be wiped by next line
			m_mostRecentCommand.reconstitute(parms);
			setFlag(HAS_PENDING_COMMAND, false);

 			aiDoCommand(&parms);
		}
		else if (m_returnToBaseFrame != 0 && now >= m_returnToBaseFrame && getFlag(ALLOW_AIR_LOCO))
		{
			m_returnToBaseFrame = 0;
			DEBUG_ASSERTCRASH(ra3ReloadByMachine || isOutOfSpecialReloadAmmo() == false, ("Hmm, this seems unlikely -- isOutOfSpecialReloadAmmo()==false"));
			setFlag(USE_SPECIAL_RETURN_LOCO, false);
			setLastCommandSource( CMD_FROM_AI );
			getStateMachine()->setState(RETURNING_FOR_LANDING);
		}
		else if (m_returnToBaseFrame  == 0 && d->m_returnToBaseIdleTime > 0 && getFlag(ALLOW_AIR_LOCO))
		{
			m_returnToBaseFrame = now + d->m_returnToBaseIdleTime;
		}
	}
	else
	{
		if (pp != nullptr)
		{
			pp->setHealee(getObject(), false);
		}
		m_returnToBaseFrame = 0;
		if (!ra3ReloadByMachine && getFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD) &&
						isOutOfSpecialReloadAmmo() && getFlag(ALLOW_AIR_LOCO))
		{
			setFlag(USE_SPECIAL_RETURN_LOCO, true);
			setFlag(HAS_PENDING_COMMAND, true);
			setFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD, false);
			setLastCommandSource( CMD_FROM_AI );
			getStateMachine()->setState(RETURNING_FOR_LANDING);
		}
	}

	Real minHeight = friend_getMinHeight();
	if( pp )
	{
		minHeight += pp->getLandingDeckHeightOffset();
	}

	Drawable* draw = jet->getDrawable();
	if (draw != nullptr)
	{
		StateID id = getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() );	// (F10) in Generals' numbers
		Bool needToCheckMinHeight = (id >= JETAISTATETYPE_FIRST && id <= JETAISTATETYPE_LAST) ||
																	!jet->isAboveTerrain() ||
																	!getFlag(ALLOW_AIR_LOCO);
		if( needToCheckMinHeight || jet->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
		{
			Real ht = jet->isAboveTerrain() ? jet->getHeightAboveTerrain() : 0;
			if (ht < minHeight)
			{
				Matrix3D tmp(1);
				tmp.Set_Z_Translation(minHeight - ht);
				draw->setInstanceMatrix(&tmp);
			}
			else
			{
				draw->setInstanceMatrix(nullptr);
			}
		}
		else
		{
			draw->setInstanceMatrix(nullptr);
		}
	}

	PhysicsBehavior* physics = jet->getPhysics();
	if (physics->getVelocityMagnitude() > 0 && getFlag(ALLOW_AIR_LOCO))
		jet->setModelConditionState(MODELCONDITION_JETEXHAUST);
	else
		jet->clearModelConditionState(MODELCONDITION_JETEXHAUST);

	if (jet->testStatus(OBJECT_STATUS_IS_ATTACKING))
	{
		if (!ra3JetAttackLocoOff())	// (rules 4, E148 12-05, 4B JET_ATTACKLOCO: see ra3JetAttackLocoOff)
			m_attackLocoExpireFrame = now + d->m_attackLocoPersistTime;
		m_attackersMissExpireFrame = now + d->m_attackersMissPersistTime;
	}
	else
	{
		if (m_attackLocoExpireFrame != 0 && now >= m_attackLocoExpireFrame)
		{
			m_attackLocoExpireFrame = 0;
#if !RETAIL_COMPATIBLE_CRC
			// TheSuperHackers @bugfix arcticdolphin 04/03/2026 Reset locomotor when attack locomotor timer expires.
			// Relevant for the Supersonic Mode of the USA Aurora.
			chooseLocomotorSet(LOCOMOTORSET_NORMAL);
#endif
		}
		if (m_attackersMissExpireFrame != 0 && now >= m_attackersMissExpireFrame)
		{
			m_attackersMissExpireFrame = 0;
		}
	}

	if (m_attackLocoExpireFrame != 0)
	{
		chooseLocomotorSet(d->m_attackingLoco);
	}
	else if (getFlag(USE_SPECIAL_RETURN_LOCO))
	{
		chooseLocomotorSet(d->m_returningLoco);
	}


	if( !jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
	{
		Drawable *draw = jet->getDrawable();
		if( draw )
		{
			if( getFlag(TAKEOFF_IN_PROGRESS) ||
					getFlag(LANDING_IN_PROGRESS) ||
					getObject()->isSignificantlyAboveTerrain() ||
					isMoving() ||
					isWaitingForPath() )
			{
				if( !m_enginesOn )
				{
					//We just started moving, therefore turn on the engines!
					draw->enableAmbientSound( TRUE );
					m_enginesOn = TRUE;
				}
			}
			else if( m_enginesOn )
			{
				//We're no longer moving, so turn off the engines!
				draw->enableAmbientSound( FALSE );
				m_enginesOn = FALSE;
			}
		}
	}


	/*UpdateSleepTime ret =*/ RA3AIUpdateInterface::update();
	//return (mine < ret) ? mine : ret;
	/// @todo srj -- someday, make sleepy. for now, must not sleep.
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::setLocomotorGoalNoneOld()
{
	if ((getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS)) &&
			getFlag(ALLOW_AIR_LOCO) && !getFlag(ALLOW_CIRCLING))
	{
		Object* jet = getObject();
		Coord3D desiredPos = *jet->getPosition();
		const Coord3D* dir = jet->getUnitDirectionVector2D();
		desiredPos.x += dir->x * 1000.0f;
		desiredPos.y += dir->y * 1000.0f;
		setLocomotorGoalPositionExplicit(desiredPos);
	}
	else
	{
		RA3AIUpdateInterface::setLocomotorGoalNone();
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::getSneakyTargetingOffsetOld(Coord3D* offset) const
{
	if (m_attackersMissExpireFrame != 0 && TheGameLogic->getFrame() < m_attackersMissExpireFrame)
	{
		if (offset)
		{
			const RA3JetAIUpdateModuleData* d = getRA3JetAIUpdateModuleData();
			const Object* jet = getObject();
			const Coord3D* dir = jet->getUnitDirectionVector2D();
			offset->x = dir->x * d->m_sneakyOffsetWhenAttacking;
			offset->y = dir->y * d->m_sneakyOffsetWhenAttacking;
			offset->z = 0.0f;
		}
		return true;
	}
	else
	{
		return false;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::isAllowedToMoveAwayFromUnitOld() const
{
	// parked (or landing) units don't get to do this.
	if (!getFlag(ALLOW_AIR_LOCO) || getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS))
		return false;

	return RA3AIUpdateInterface::isAllowedToMoveAwayFromUnit();
}

//-------------------------------------------------------------------------------------------------
Bool RA3JetAIUpdate::chooseLocomotorSetOld(LocomotorSetType wst)
{
	const RA3JetAIUpdateModuleData* d = getRA3JetAIUpdateModuleData();
	if (!getFlag(ALLOW_AIR_LOCO))
	{
		wst = LOCOMOTORSET_TAXIING;
	}
	else if (m_attackLocoExpireFrame != 0)
	{
		wst = d->m_attackingLoco;
	}
	else if (getFlag(USE_SPECIAL_RETURN_LOCO))
	{
		wst = d->m_returningLoco;
	}
	return RA3AIUpdateInterface::chooseLocomotorSet(wst);
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::getProducerLocationOld()
{
	if (getFlag(HAS_PRODUCER_LOCATION))
		return;

	Object* jet = getObject();
	Object* airfield = TheGameLogic->findObjectByID( jet->getProducerID() );
	if (airfield == nullptr)
		m_producerLocation = *jet->getPosition();
	else
		m_producerLocation = *airfield->getPosition();

	/*
		if we aren't allowed to fly, then we should be parked (or at least taxiing),
		which implies we have a parking place reserved. If we don't, it's probably
		because we were directly spawned via script (or directly placed on the map).
		So, check to see if we have no parking place, and if not, quietly enable flight.
	*/
	ParkingPlaceBehaviorInterface* pp = getPP(jet->getProducerID());
	if (!pp || !pp->hasReservedSpace(jet->getID()))
	{
		friend_setAllowAirLoco(true);
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		ra3BornHover(this, jet, airfield);	// (S-E2b W-3d) a drone its master made: it rises from where it is made, then hovers
	}
	else
	{
		friend_setAllowAirLoco(false);
		chooseLocomotorSet(LOCOMOTORSET_TAXIING);
	}

	setFlag(HAS_PRODUCER_LOCATION, true);

}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::privateGetRepairedOld( Object *repairDepot, CommandSourceType cmdSource )
{
	// we are already landing. just ignore it.
	if (getFlag(LANDING_IN_PROGRESS))
		return;

	// sanity, if we can't get repaired from here get out of here
	if( TheActionManager->canGetRepairedAt( getObject(), repairDepot, cmdSource ) == FALSE )
		return;

	// dock with the repair depot
	doLandingCommand( repairDepot, cmdSource );

}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::leaveHangarOld( Object *ignoreObject, CommandSourceType cmdSource )
{
	getStateMachine()->clear();
	if( ignoreObject )
		ignoreObstacle( ignoreObject );
	setLastCommandSource( cmdSource );
	if (getObject()->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
		getStateMachine()->setState( TAKING_OFF_AWAIT_CLEARANCE );
	else
		getStateMachine()->setState( TAXI_FROM_HANGAR );
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::privateEnterOld( Object *objectToEnter, CommandSourceType cmdSource )
{
	// we are already landing. just ignore it.
	if (getFlag(LANDING_IN_PROGRESS))
		return;

	if( !TheActionManager->canEnterObject( getObject(), objectToEnter, cmdSource, DONT_CHECK_CAPACITY ) )
		return;

	doLandingCommand(objectToEnter, cmdSource);
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::doLandingCommand(Object *airfield, CommandSourceType cmdSource)
{
	if (getObject()->isKindOf(KINDOF_PRODUCED_AT_HELIPAD))
	{
		m_landingPosForHelipadStuff = *airfield->getPosition();

		Coord3D tmp;
		FindPositionOptions options;
		options.maxRadius = airfield->getGeometryInfo().getBoundingCircleRadius() * 10.0f;
		if (ThePartitionManager->findPositionAround(&m_landingPosForHelipadStuff, &options, &tmp))
			m_landingPosForHelipadStuff = tmp;
	}

	for (BehaviorModule** i = airfield->getBehaviorModules(); *i; ++i)
	{
		ParkingPlaceBehaviorInterface* pp = (*i)->getParkingPlaceBehaviorInterface();
		if (pp == nullptr)
			continue;

		if (getObject()->isKindOf(KINDOF_PRODUCED_AT_HELIPAD) ||
				pp->reserveSpace(getObject()->getID(), friend_getParkingOffset(), nullptr))
		{
			// if we had a space at another airfield, release it
			ParkingPlaceBehaviorInterface* oldPP = getPP(getObject()->getProducerID());
			if (oldPP != nullptr && oldPP != pp)
			{
				oldPP->releaseSpace(getObject()->getID());
			}

			getObject()->setProducer(airfield);
			DEBUG_ASSERTCRASH(isOutOfSpecialReloadAmmo() == false, ("Hmm, this seems unlikely -- isOutOfSpecialReloadAmmo()==false"));
			setFlag(USE_SPECIAL_RETURN_LOCO, false);
			setFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD, false);
			setLastCommandSource( cmdSource );
			getStateMachine()->setState(RETURNING_FOR_LANDING);
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::aiDoCommandOld(const AICommandParms* parms)
{
	// call this from aiDoCommand as well as update, because this can
	// be called before update ever is... if the unit is placed on a map,
	// and a script tells it to do something with a condition of TRUE!
	getProducerLocation();

	if (!isAllowedToRespondToAiCommands(parms))
		return;

	// note that we always store this, even if nothing will be "pending".
	m_mostRecentCommand.store(*parms);

	// (rules 4, S-E2b W-3d; r36 candidate 11, STAND-IN) CSE_RA3_W_RISE_ACQUIRE_OFF=1: a drone its master made, rising at
	// birth, keeps the order till its top (ra3BornRiseHolds), as under a take-off just below
	if (ra3BornRiseHolds())
	{
		setFlag(HAS_PENDING_COMMAND, true);
		return;
	}

	if (getFlag(LANDING_IN_PROGRESS) &&
	    getRA3JetAIUpdateModuleData()->m_ra3TransportHelicopter &&
	    getStateMachine()->aiStateTypeOf(getStateMachine()->getCurrentStateID()) == RA3_LAND_HERE &&
	    parms->m_cmdSource == CMD_FROM_PLAYER &&
	    parms->m_cmd != AICMD_EVACUATE && parms->m_cmd != AICMD_EXIT && parms->m_cmd != AICMD_IDLE &&
	    RA3Pathfinder::ra3Rules4Game() &&
	    !(CSE_LOGIC_ENV("CSE_RA3_TWINBLADE_TRANSPORT_OLD") && CSE_LOGIC_ENV("CSE_RA3_TWINBLADE_TRANSPORT_OLD")[0] == '1') &&
	    !(CSE_LOGIC_ENV("CSE_RA3_HELI_TRANSPORT_BOARD_OLD") && CSE_LOGIC_ENV("CSE_RA3_HELI_TRANSPORT_BOARD_OLD")[0] == '1'))
	{
		getStateMachine()->clear();
		friend_setLandingInProgress(false);
		friend_setAllowAirLoco(true);
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	}

	// (7904E0's 7 and 82CFC0, E1) let them out: an AIRCRAFT in the air (AIRBORNE_TARGET) is given command 3, to the ground under it: 28
	// brings it down, lets them out and takes it up (811530). One on the ground lets them out where it is
	const Bool ra3Out = parms->m_cmd == AICMD_EVACUATE && ra3TakesStateItself( AICMD_EVACUATE );
	if (ra3Out && getObject()->isAirborneTarget())
	{
		const ContainModuleInterface *contain = getObject()->getContain();
		if (contain == nullptr || contain->getContainCount() == 0)
			return;
		AICommandParms down(AICMD_MOVE_TO_POSITION_AND_EVACUATE, parms->m_cmdSource);
		down.m_pos = *getObject()->getPosition();
		down.m_pos.z = TheTerrainLogic->getLayerHeight( down.m_pos.x, down.m_pos.y, TheTerrainLogic->getHighestLayerForDestination( &down.m_pos ) );
		aiDoCommand(&down);
		return;
	}

	if ((getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS)) && !ra3OrdersAtOnce())
	{
		// have to wait for takeoff or landing to complete, just store the sucker
		setFlag(HAS_PENDING_COMMAND, true);
		return;
	}
	else if (parms->m_cmd == AICMD_IDLE && getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() ) == RELOAD_AMMO)	// (F10)
	{
		// uber-special-case... if we are told to idle, but are reloading ammo, ignore it for now,
		// since we're already doing "nothing" and responding to this will cease our reload...
		// don't just return, tho, in case we were (say) reloading during a guard stint.
		setFlag(HAS_PENDING_COMMAND, true);
		return;
	}
	// (721AD0, E1: command 5 is the root's 0 for an aircraft as for the rest, JetAIUpdate has the same slot; no way home in it).
	// CSE_RA3_AIR_STOP_OLD=1: Zero Hour's, a plane told to stop in the air goes home
	else if( parms->m_cmd == AICMD_IDLE && !(SageFsm::nativeRow(getObject(), 54) && ra3Landing112(CSE_LOGIC_ENV("CSE_RA3_AIR_STOP_OLD"))) &&
		getObject()->isAirborneTarget() && !getObject()->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) &&
		m_ra3ReturnTo == INVALID_ID )
	{
		getStateMachine()->clear();
		setLastCommandSource( CMD_FROM_AI );
		getStateMachine()->setState( RETURNING_FOR_LANDING );
		return;
	}
	// CustomSageEngine (Red Alert 3, R6.6): a transport helicopter told to let its passengers out while flying lands first
	else if (!ra3Out && getRA3JetAIUpdateModuleData()->m_ra3TransportHelicopter && getFlag(ALLOW_AIR_LOCO) &&
	         (parms->m_cmd == AICMD_EVACUATE || parms->m_cmd == AICMD_EXIT))
	{
		m_mostRecentCommand.store(*parms);
		setFlag(HAS_PENDING_COMMAND, true);
		getStateMachine()->clear();
		setLastCommandSource( CMD_FROM_AI );
		getStateMachine()->setState( RA3_LAND_HERE );
		return;
	}
	// (rules 4, F10; round 24 B A4 / 24.2.4, air24 E1: 787500 stores an order only while the machine is locked or the
	// unit disabled) an aircraft whose machine is Red Alert 3's (its 54 native) takes a move or an attack on its pad as in
	// the air: those rows' children begin with 1002, which takes it off; not Generals' take-off first with the order
	// pending. The orders into Generals' states (guard-retaliate, hunt, ...: no 1002) still take off first
	else if (!getFlag(ALLOW_AIR_LOCO) && !(m_ra3LandedHere && (parms->m_cmd == AICMD_EVACUATE || parms->m_cmd == AICMD_EXIT)) &&
	         !((ra3OrderTakesOffItself(parms->m_cmd) || ra3TakesStateItself(parms->m_cmd) || ra3AttackMoveTakesOffItself(getRA3JetAIUpdateModuleData()->m_stateMachineMode, parms->m_cmd)) &&
	           SageFsm::nativeRow(getObject(), 54)))
	{
#if RETAIL_COMPATIBLE_CRC
		// RA3 (as the tweak below, which retail-compatible builds leave out): a parked aircraft out of ammo keeps an
		// offensive command till it has reloaded, instead of taking off and coming straight back.
		if (TheGlobalData->m_ra3Only && isOutOfSpecialReloadAmmo())
		{
			switch (parms->m_cmd)
			{
				case AICMD_ATTACKMOVE_TO_POSITION:
				case AICMD_ATTACK_AREA:
				case AICMD_ATTACK_OBJECT:
				case AICMD_ATTACK_POSITION:
				case AICMD_ATTACK_TEAM:
				case AICMD_FORCE_ATTACK_OBJECT:
				case AICMD_GUARD_AREA:
				case AICMD_GUARD_OBJECT:
				case AICMD_GUARD_POSITION:
				case AICMD_GUARD_RETALIATE:
				case AICMD_HUNT:
					setFlag(HAS_PENDING_COMMAND, true);
					return;
				default:
					break;
			}
		}
#endif
		switch (parms->m_cmd)
		{
			case AICMD_IDLE:
			case AICMD_BUSY:
			case AICMD_FOLLOW_EXITPRODUCTION_PATH:
				// don't need (or want) to take off for these
				break;

#if !RETAIL_COMPATIBLE_CRC
			// TheSuperHackers @tweak Stubbjax 23/01/2026 Parked jets now defer offensive commands when out of ammo.
			case AICMD_ATTACKMOVE_TO_POSITION:
			case AICMD_ATTACK_AREA:
			case AICMD_ATTACK_OBJECT:
			case AICMD_ATTACK_POSITION:
			case AICMD_ATTACK_TEAM:
			case AICMD_FORCE_ATTACK_OBJECT:
			case AICMD_GUARD_AREA:
			case AICMD_GUARD_OBJECT:
			case AICMD_GUARD_POSITION:
			case AICMD_GUARD_RETALIATE:
			case AICMD_HUNT:
				if (isOutOfSpecialReloadAmmo())
				{
					setFlag(HAS_PENDING_COMMAND, true);
					return;
				}

				FALLTHROUGH;
#endif

			case AICMD_ENTER:
			case AICMD_GET_REPAIRED:

				// if we're already parked at the airfield in question, just ignore.
				if (isParkedAt(parms->m_obj))
					return;

				FALLTHROUGH; // else fall thru to the default case!

			default:
			{
				// nuke any existing pending cmd
				m_mostRecentCommand.store(*parms);
				setFlag(HAS_PENDING_COMMAND, true);

				getStateMachine()->clear();
				setLastCommandSource( CMD_FROM_AI );
				getStateMachine()->setState( TAKING_OFF_AWAIT_CLEARANCE );

				return;
			}
		}
	}

	switch (parms->m_cmd)
	{
		case AICMD_GUARD_POSITION:
		case AICMD_GUARD_OBJECT:
		case AICMD_GUARD_AREA:
		case AICMD_HUNT:
		case AICMD_GUARD_RETALIATE:
			setFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD, true);
			break;
		default:
			setFlag(ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD, false);
			break;
	}

	setFlag(HAS_PENDING_COMMAND, false);
	RA3AIUpdateInterface::aiDoCommand(parms);
}

//-------------------------------------------------------------------------------------------------
/// the switches' ways alone need an update of its own (ra3StepsAsBase)
UpdateSleepTime RA3JetAIUpdate::update()
{
	ra3AnswerCall();
	return ra3StepsAsBase() ? RA3AIUpdateInterface::update() : isOwn() ? ra3OldStep() : updateOld();
}

//-------------------------------------------------------------------------------------------------
/// its place, a drone's rise at birth, an attack or a way back it was made with, an order kept, its engine's sound
UpdateSleepTime RA3JetAIUpdate::ra3OldStep()
{
	if ( getObject()->getAI() != this && getObject()->getAI() != nullptr )
		return UPDATE_SLEEP_FOREVER;		// (722700, 7AF220) the Sea-Wing on the water
	getProducerLocation();
	ra3BornRiseStep();

	if ( m_ra3AttackPending )
	{
		m_ra3AttackPending = FALSE;
		Object *victim = TheGameLogic->findObjectByID( m_ra3AttackVictim );
		if ( victim != nullptr && !victim->isEffectivelyDead() )
			aiAttackObject( victim, NO_MAX_SHOTS_LIMIT, m_ra3AttackSource );
		else
			aiAttackPosition( &m_ra3AttackPos, NO_MAX_SHOTS_LIMIT, m_ra3AttackSource );
	}
	if ( m_ra3ReturnTo != INVALID_ID )
	{
		const SageMachine *machine = dynamic_cast<const SageMachine *>( getStateMachine() );
		if ( !( machine != nullptr && machine->getMode() == 14 ) && ra3UpdateReturnToSource() )		// (14's 54 is its way back)
			return UPDATE_SLEEP_NONE;
	}

	m_returnToBaseFrame = 0;
	if ( getFlag( HAS_PENDING_COMMAND ) && RA3AIUpdateInterface::isIdle() &&
		getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() ) != RELOAD_AMMO )
	{
		AICommandParms kept( AICMD_MOVE_TO_POSITION, CMD_FROM_AI );
		m_mostRecentCommand.reconstitute( kept );
		setFlag( HAS_PENDING_COMMAND, false );
		aiDoCommand( &kept );
	}
	engineSound();

	RA3AIUpdateInterface::update();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3JetAIUpdate::engineSound()
{
	const Object *jet = getObject();
	Drawable *draw = jet->getDrawable();
	if ( draw == nullptr || jet->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
		return;
	const Bool runs = getFlag( TAKEOFF_IN_PROGRESS ) || getFlag( LANDING_IN_PROGRESS ) || jet->isSignificantlyAboveTerrain() || isMoving() || isWaitingForPath();
	if ( runs == m_enginesOn )
		return;
	draw->enableAmbientSound( runs );
	m_enginesOn = runs;
}
