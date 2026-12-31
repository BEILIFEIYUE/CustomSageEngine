// RA3TeleportStoredObjectsSpecialPowerOld.inl: sending as it went before (CSE_RA3_CHRONO_POWERS_OLD=1). Part of RA3TeleportStoredObjectsSpecialPower.cpp

void RA3TeleportStoredObjectsSpecialPower::doSpecialPowerAtObjectOld( Object *obj, UnsignedInt commandOptions )
{
	const RA3TeleportStoredObjectsSpecialPowerModuleData *d = data();
	if (!obj || getObject()->isDisabled() || obj->isEffectivelyDead() || !ra3ConditionsAllow(obj))
		return;
	if (d->m_filter.isSet() && !d->m_filter.matches(obj, getObject()))
		return;
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	if (ra3TpChronoSwitch(CSE_LOGIC_ENV("CSE_RA3_CHRONOSWAP_FX_OLD")) && d->m_initiateFX)
		SageFXList::doFXPos(d->m_initiateFX, obj->getPosition());
	RA3TeleportStoredObjectsUpdate *chrono = linkedUpdate();
	if (RA3StoreObjectsSpecialPower::ra3TimeOn() && chrono && chrono->ra3HasTeleportData())
	{
		ra3AtObject(obj);
		return;
	}
	RA3StoreObjectsSpecialPower *store = linkedStore();
	Object *first = store ? TheGameLogic->findObjectByID(store->storedObject()) : nullptr;
	if (store)
		store->clearStored();
	if (first && first != obj && !first->isEffectivelyDead() && chrono)
		chrono->startSwap(first->getID(), obj->getID(), d->m_swapDelay, linkID());
}

void RA3TeleportStoredObjectsSpecialPower::doSpecialPowerAtLocationOld( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const RA3TeleportStoredObjectsSpecialPowerModuleData *d = data();
	if (!loc || getObject()->isDisabled() || !ra3ConditionsAllow(nullptr))
		return;
	RA3SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	if (ra3TpChronoSwitch(CSE_LOGIC_ENV("CSE_RA3_CHRONOSWAP_FX_OLD")) && d->m_initiateFX)
		SageFXList::doFXPos(d->m_initiateFX, loc);
	RA3TeleportStoredObjectsUpdate *chrono = linkedUpdate();
	if (RA3StoreObjectsSpecialPower::ra3TimeOn() && chrono && chrono->ra3HasTeleportData())
	{
		ra3AtLocation(*loc);
		return;
	}
	if (d->m_ocl)
		RA3ObjectCreationList::create(d->m_ocl, getObject(), loc, loc, INVALID_ANGLE);
	RA3StoreObjectsSpecialPower *store = linkedStore();
	Coord3D from;
	if (store && store->storedPlace(from))
	{
		const RA3StoreObjectsSpecialPowerModuleData *sd = store->data();
		store->clearStored();
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&from, sd->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		std::vector<ObjectID> sent;
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == getObject() || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_MASKED))
				continue;
			if (sd->m_filter.isSet() && !sd->m_filter.matches(o, getObject()))
				continue;
			Object *goes = o;
			if (Object *squad = RA3HordeMemberUpdate::squadOf(o))
				goes = squad;
			if (std::find(sent.begin(), sent.end(), goes->getID()) != sent.end())
				continue;
			sent.push_back(goes->getID());
			Coord3D to = *loc;
			to.x += goes->getPosition()->x - from.x;
			to.y += goes->getPosition()->y - from.y;
			if (chrono)
				chrono->startMove(goes->getID(), to, d->m_swapDelay, linkID());
		}
		return;
	}
	Object *first = store ? TheGameLogic->findObjectByID(store->storedObject()) : nullptr;
	if (store)
		store->clearStored();
	if (first && !first->isEffectivelyDead() && chrono)
		chrono->startMove(first->getID(), *loc, d->m_swapDelay, linkID());
}
