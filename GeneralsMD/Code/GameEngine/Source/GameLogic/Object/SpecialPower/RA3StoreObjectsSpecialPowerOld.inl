// RA3StoreObjectsSpecialPowerOld.inl: storing as it went before (GGC_RA3_CHRONO_POWERS_OLD=1). Part of RA3StoreObjectsSpecialPower.cpp

void RA3StoreObjectsSpecialPower::doSpecialPowerAtObjectOld( Object *obj, UnsignedInt commandOptions )
{
	const RA3StoreObjectsSpecialPowerModuleData *d = data();
	if (!obj || getObject()->isDisabled() || obj->isEffectivelyDead() || !ra3ConditionsAllow(obj))
		return;
	if (d->m_filter.isSet() && !d->m_filter.matches(obj, getObject()))
		return;
	if (d->m_radius > 0)
	{
		doSpecialPowerAtLocationOld(obj->getPosition(), INVALID_ANGLE, commandOptions);
		return;
	}
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	const Bool stage1CancelFix = ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD"));
	const Bool chronoSwapFxFix = ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD"));
	if (chronoSwapFxFix && d->m_initiateFX)
		SageFXList::doFXPos(d->m_initiateFX, obj->getPosition());
	if (ra3NewWay())
	{
		ra3AtObject(obj);
		if (stage1CancelFix && !ra3RiftSplit())
		{
			const RA3TeleportStoredObjectsSpecialPower *tp = linkedTeleportPower();
			if (tp && !tp->data()->m_riftTeleport)
				ra3ReadyNow();
		}
		return;
	}
	m_stored = obj->getID();
}

void RA3StoreObjectsSpecialPower::doSpecialPowerAtLocationOld( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const RA3StoreObjectsSpecialPowerModuleData *d = data();
	if (!loc || getObject()->isDisabled() || !ra3ConditionsAllow(nullptr))
		return;
	RA3SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	const Bool stage1CancelFix = ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD"));
	const Bool chronoSwapFxFix = ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD"));
	if (chronoSwapFxFix && d->m_initiateFX)
		SageFXList::doFXPos(d->m_initiateFX, loc);
	if (ra3NewWay())
	{
		const RA3TeleportStoredObjectsUpdate *upd = linkedTeleportUpdate();
		ra3AtLocation(*loc);
		if (stage1CancelFix && !ra3RiftSplit() && !(d->m_riftDuration > 0 && upd && upd->ra3HasTeleportData()))
		{
			const RA3TeleportStoredObjectsSpecialPower *tp = linkedTeleportPower();
			if (tp && !tp->data()->m_riftTeleport)
				ra3ReadyNow();
		}
		return;
	}
	RA3TeleportStoredObjectsUpdate *chrono = linkedTeleportUpdate();
	if (d->m_ocl)
		RA3ObjectCreationList::create(d->m_ocl, getObject(), loc, loc, INVALID_ANGLE);
	std::vector<ObjectID> ids;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(loc, d->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == getObject() || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_MASKED))
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(o, getObject()))
			continue;
		ids.push_back(o->getID());
	}
	if (d->m_riftDuration > 0 && chrono && !ids.empty())
		chrono->startRift(ids, d->m_riftDelay, d->m_riftDuration, linkID());
	else
	{
		m_place = *loc;
		m_hasPlace = TRUE;
		m_stored = ids.empty() ? INVALID_ID : ids.front();
	}
}
