// RA3EjectPassengersUpdateOld.inl: the passengers thrown out as it went before it was on the ability machine (CSE_RA3_ABILITY_KINDS_OLD=1).
// Part of RA3EjectPassengersUpdate.cpp

//-------------------------------------------------------------------------------------------------
Bool RA3EjectPassengersUpdate::startOld( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj, const Coord3D *targetPos )
{
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || m_state != STATE_IDLE)
		return FALSE;
	ContainModuleInterface *contain = obj->getContain();
	if (!contain || contain->getContainCount() == 0)
		return FALSE;
	m_targeted = !d->m_ignoreTargetLocation && (targetObj != nullptr || targetPos != nullptr);
	m_placeOld = !m_targeted ? *obj->getPosition() : (targetObj ? *targetObj->getPosition() : (targetPos ? *targetPos : *obj->getPosition()));
	m_state = m_targeted && d->m_oldRange > 0.0f ? STATE_APPROACH : STATE_EJECTING;
	m_nextEject = TheGameLogic->getFrame();
	m_ejected = 0;
	m_moving = FALSE;
	const UnsignedInt initCount = contain->getContainCount();
	m_ejectAngle = 0.0f;
	m_stepAngle = initCount > 0 ? (2.0f * PI / (Real)initCount) : 0.0f;
	m_cooldownTriggered = FALSE;
	if (ra3EjectRestore(d))	// (rules 4, E179 12-06, M-13's rest: the family's 0x55)
		if (AIUpdateInterface *ai = obj->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3StoreCommand();
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::callOffOnCommand()
{
	if (!RA3Pathfinder::ra3EjectSurfaceFifoOn() || m_state == STATE_IDLE)
		return;
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	if (RA3SpecialAbilityUpdate::optParseOn() && ((d->m_abilityOptions[0] >> 12) & 1u) != 0)
		return;
	m_state = STATE_IDLE;
	m_moving = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** The next passenger out: to the place (spread around it), or below it */
//-------------------------------------------------------------------------------------------------
Bool RA3EjectPassengersUpdate::ejectOne()
{
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	Object *obj = getObject();
	ContainModuleInterface *contain = obj->getContain();
	const ContainedItemsList *items = contain ? contain->getContainedItemsList() : nullptr;
	if (!items || items->empty())
		return FALSE;
	Object *passenger = items->front();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool fifoGate = RA3Pathfinder::ra3EjectSurfaceFifoOn();
	Coord3D land = m_targeted ? m_placeOld : *obj->getPosition();
	if (fifoGate)
	{
		if (!m_cooldownTriggered)
		{
			if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, d->m_specialPowerTemplate))
				spm->markSpecialPowerTriggered(&m_placeOld);
			m_cooldownTriggered = TRUE;
		}
		if (d->m_radius != 0.0f)
		{
			land.x += d->m_radius * DETMATH_cosf(m_ejectAngle);
			land.y += d->m_radius * DETMATH_sinf(m_ejectAngle);
		}
		m_ejectAngle += m_stepAngle;
		land.z = TheTerrainLogic->getGroundHeight(land.x, land.y);
		if (RA3Pathfinder::ra3LandingSurfaceKillOn())
		{
			Real waterZ = 0.0f;
			if (TheTerrainLogic->isUnderwater(land.x, land.y, &waterZ) && waterZ > land.z)
				land.z = waterZ;
		}
		if (TheAI && !RA3Pathfinder::get()->ra3EjectDropCellLegal(obj, passenger, land))
			return FALSE;
		contain->removeFromContain(passenger, TRUE);
	}
	else
	{
		contain->removeFromContain(passenger, TRUE);
		// (around the place: each one a little apart; the first in the middle)
		if (m_ejected > 0)
		{
			const Real angle = (Real)m_ejected * 2.4f, r = 12.0f + 4.0f * (Real)(m_ejected % 4);
			land.x += r * DETMATH_cosf(angle);
			land.y += r * DETMATH_sinf(angle);
		}
		land.z = TheTerrainLogic->getGroundHeight(land.x, land.y);
		if (RA3Pathfinder::ra3LandingSurfaceKillOn())
		{
			Real waterZ = 0.0f;
			if (TheTerrainLogic->isUnderwater(land.x, land.y, &waterZ) && waterZ > land.z)
				land.z = waterZ;
		}
	}
	// how long it is in the air: the man-cannon's flight at Speed (a Red Alert 3 frame is two of ours); a paratrooper's
	// fall from Height at about 75 a second
	UnsignedInt flight;
	if (m_targeted)
	{
		const Real dx = land.x - obj->getPosition()->x, dy = land.y - obj->getPosition()->y;
		const Real perFrame = d->m_speed > 0.0f ? d->m_speed * 0.5f : 10.0f;
		flight = (UnsignedInt)(sqrtf(dx * dx + dy * dy) / perFrame) + 1;
	}
	else
		flight = (UnsignedInt)(d->m_height / 2.5f) + 1;
	const char *manCannonOld = CSE_LOGIC_ENV("CSE_RA3_MANCANNON_FX_BONE_OLD");
	const Bool exactBoneFX = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(manCannonOld != nullptr && manCannonOld[0] == '1');
	Matrix3D ejectMtx = *obj->getTransformMatrix();
	Coord3D bonePos = *obj->getPosition();
	Bool hasEjectBone = FALSE;
	if (!d->m_ejectionBoneName.isEmpty() && obj->getDrawable())
	{
		if (obj->getSingleLogicalBonePosition(d->m_ejectionBoneName.str(), &bonePos, &ejectMtx))
			hasEjectBone = TRUE;
	}
	if (d->m_ejectionFX)
	{
		if (exactBoneFX && hasEjectBone)
			SageFXList::doFXPos(d->m_ejectionFX, &bonePos, &ejectMtx);
		else
			SageFXList::doFXObj(d->m_ejectionFX, obj);
	}
	if (ra3EjectThrowOn() && RA3PhysicsBehavior::of(passenger) != nullptr)
	{
		Coord3D from = bonePos;
		const Bool atBone = d->m_ejectionFX != nullptr && hasEjectBone;		// (only with an effect is the bone looked at)
		if (atBone)
		{
			Vector3 world;
			Matrix3D::Transform_Vector(ejectMtx, Vector3(d->m_ejectionBoneOffset.x, d->m_ejectionBoneOffset.y, d->m_ejectionBoneOffset.z), &world);
			from.set(world.X, world.Y, world.Z);
		}
		throwOut(passenger, land, atBone ? &from : nullptr);
		++m_ejected;
		return TRUE;
	}
	setFlying(passenger, TRUE);
	Flying f;
	f.id = passenger->getID();
	f.landFrame = now + flight;
	f.landPos = land;
	f.fromPos = hasEjectBone ? bonePos : *obj->getPosition();
	if (exactBoneFX && hasEjectBone)
	{
		Vector3 worldOff;
		Matrix3D::Transform_Vector(ejectMtx, Vector3(d->m_ejectionBoneOffset.x, d->m_ejectionBoneOffset.y, d->m_ejectionBoneOffset.z), &worldOff);
		f.fromPos.x = worldOff.X;
		f.fromPos.y = worldOff.Y;
		f.fromPos.z = worldOff.Z;
	}
	else
	{
		f.fromPos.x += d->m_ejectionBoneOffset.x;
		f.fromPos.y += d->m_ejectionBoneOffset.y;
		f.fromPos.z += d->m_ejectionBoneOffset.z;
	}
	f.startFrame = now;
	f.fallFrame = f.landFrame;
	f.topZ = land.z;
	if (!hiddenFlight())
	{
		// (seen: the man-cannon's shot up to Height over the place, then the parachute; a paratrooper from where it is.
		// Down under the parachute at UnitAISettings' ParachuteDriftSpeed a frame (7F40D0, UnitAIDriftState's update: 4 in Red
		// Alert 3's data, 8 in Uprising's): the original's conscript opens it about f4050 and is still in the air at f4070)
		const Real FALL_PER_FRAME = std::max(0.1f, SageUnitAISettings::get().m_parachuteDriftSpeed);
		f.fromPos.z += 20.0f;
		f.topZ = m_targeted ? land.z + d->m_height : f.fromPos.z;
		f.fallFrame = m_targeted ? now + flight : now;
		f.landFrame = f.fallFrame + (UnsignedInt)(std::max(0.0f, f.topZ - land.z) / FALL_PER_FRAME) + 1;
	}
	m_flying.push_back(f);
	if (!hiddenFlight())
		moveFlying(passenger, f, now);
	if (!fifoGate && m_ejected == 0)
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, d->m_specialPowerTemplate))
			spm->markSpecialPowerTriggered(&m_placeOld);
	++m_ejected;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3EjectPassengersUpdate::stepOld()
{
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	stepFlights();
	if (m_state == STATE_IDLE)
		return m_flying.empty() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
	// If the launcher was disabled while idle/finished, do not abort an active approach unless dead; just keep flying updated
	if (obj->isDisabled() && !obj->isEffectivelyDead())
		return UPDATE_SLEEP_NONE;
	ContainModuleInterface *contain = obj->getContain();
	if (obj->isEffectivelyDead() || !contain || contain->getContainCount() == 0)
	{
		if (!obj->isEffectivelyDead())
		{
			if (d->m_runOffMapWhenDone)
			{
				if (RA3RunOffMapBehavior *rom = RA3RunOffMapBehavior::of(obj))
					rom->triggerRunOffMap();
			}
			else if (m_moving && obj->getAI())
			{
				RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
			}
		}
		m_state = STATE_IDLE;
		return m_flying.empty() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
	}
	if (m_state == STATE_APPROACH)
	{
		const Real dx = m_placeOld.x - obj->getPosition()->x, dy = m_placeOld.y - obj->getPosition()->y;
		if (dx * dx + dy * dy > d->m_oldRange * d->m_oldRange)
		{
			AIUpdateInterface *ai = obj->getAI();
			if (!ai)
			{
				m_state = STATE_IDLE;
				return UPDATE_SLEEP_NONE;
			}
			if (!m_moving)
			{
				Coord3D goal = m_placeOld;
				RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_ABILITY, &goal, CMD_FROM_AI);
				m_moving = TRUE;
				m_walkFrom = now;	// (rules 4, SM-17) when its walk was given
			}
			// CustomSageEngine (rules 4, SM-17; IDA R34-14, E1 + E2: the ability machine 8107C0's 1 / 110, as RA3SpecialAbilityUpdate's)
			// its walk over and still out of range: with Options bit 30 (FAIL_WITH_INVALID_APPROACH: the Bullfrog's) it fails, they
			// stay in; without, it throws them from where it stands (from the next frame). STAND-IN: the walk is over when its AI
			// no longer moves (nor waits for a path) a second at least after it was given. CSE_RA3_ABILITY_RANGEBITS_OLD=1: it
			// waits there, as before
			if (m_moving && RA3SpecialAbilityUpdate::rangeBitsOn() && now >= m_walkFrom + LOGICFRAMES_PER_SECOND &&
			    !ai->isMoving() && !ai->isWaitingForPath())
			{
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
				m_moving = FALSE;
				m_state = ((d->m_abilityOptions[0] >> 30) & 1u) != 0 ? STATE_IDLE : STATE_EJECTING;
				m_nextEject = now;
			}
			return UPDATE_SLEEP_NONE;
		}
		if (m_moving && obj->getAI())
			RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
		m_moving = FALSE;
		const char *bfOld = CSE_LOGIC_ENV("CSE_RA3_BULLFROG_FACE_WATER_OLD");
		const Bool faceTargetFirst = !(bfOld != nullptr && bfOld[0] == '1') &&
			TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			m_targeted && !d->m_ignoreTargetLocation &&
			!obj->isKindOf(KINDOF_IMMOBILE) && !obj->isKindOf(KINDOF_STRUCTURE) && !obj->isKindOf(KINDOF_AIRCRAFT) &&
			obj->getAI() != nullptr;
		if (faceTargetFirst)
		{
			m_state = STATE_FACE;
			m_faceUntil = now + 3 * LOGICFRAMES_PER_SECOND;
			RA3Orders::aiFacePosition(obj->getAI(), RA3Orders::ORIGIN_ABILITY, &m_placeOld, CMD_FROM_AI);
		}
		else
		{
			m_state = STATE_EJECTING;
			m_nextEject = now;
		}
	}
	if (m_state == STATE_FACE)
	{
		Real off = DETMATH_atan2f(m_placeOld.y - obj->getPosition()->y, m_placeOld.x - obj->getPosition()->x) - obj->getOrientation();
		while (off > PI)
			off -= 2.0f * PI;
		while (off < -PI)
			off += 2.0f * PI;
		const Real tolerance = 0.15707964f;
		if (fabsf(off) >= tolerance && now < m_faceUntil)
			return UPDATE_SLEEP_NONE;
		if (fabsf(off) < tolerance)
			obj->setOrientation(DETMATH_atan2f(m_placeOld.y - obj->getPosition()->y, m_placeOld.x - obj->getPosition()->x));
		if (obj->getAI())
			RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
		m_state = STATE_EJECTING;
		m_nextEject = now;
	}
	if (m_state == STATE_EJECTING && now >= m_nextEject)
	{
		if (ejectOne())
		{
			m_nextEject = now + (d->m_timePerPassenger > 0 ? d->m_timePerPassenger : 1);
			if (contain->getContainCount() == 0)
			{
				m_state = STATE_IDLE;
				// CustomSageEngine (rules 4, E179 12-06, M-13's rest) the last one out: the kept command given back (773E10 -> 76D5D0)
				if (ra3EjectRestore(d))
					RA3SpecialAbilityUpdate::ra3GiveBackStored(obj);
			}
		}
	}
	return UPDATE_SLEEP_NONE;
}
