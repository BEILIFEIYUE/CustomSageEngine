// RA3ReconstituteStateSpecialAbilityOld.inl: the time belt as it went before it was on the ability machine (CSE_RA3_ABILITY_KINDS_OLD=1).
// Part of RA3ReconstituteStateSpecialAbility.cpp

Bool RA3ReconstituteStateSpecialAbility::goBackOld( const RA3SpecialPowerTemplate *specialPowerTemplate )
{
	const RA3ReconstituteStateSpecialAbilityModuleData *d = getRA3ReconstituteStateSpecialAbilityModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || obj->isEffectivelyDead())
		return FALSE;
	RA3StoreCurrentStateUpdate *store = RA3StoreCurrentStateUpdate::of(obj, d->m_updateModuleId);
	if (!store)
		return FALSE;
	const RA3StoreCurrentStateUpdate::Snapshot *backPtr = store->findSnapshotStepsBack(d->m_stepsBack);
	if (!backPtr)
		return FALSE;
	const RA3StoreCurrentStateUpdate::Snapshot back = *backPtr;
	const Bool ra3Restore = ra3ReconstituteRestoreOn() && RA3SpecialAbilityUpdate::optParseOn() && ((d->m_abilityOptions[0] >> 26) & 1u) != 0;
	if (ra3Restore)
		if (AIUpdateInterface *ai = obj->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3StoreCommand();
	if (d->m_leaveFX)
		SageFXList::doFXObj(d->m_leaveFX, obj);
	if (store->ringOn())
	{
		obj->setOrientation(back.facing);	// (7D42E0 E1) the health, the facing, the statuses, the layer, then the place
		if (ra3BeltStateOn())
		{
			RA3WeaponStatuses::takeAllOff(obj);
			if (back.layer != 0)
				obj->setLayer((PathfindLayerEnum)back.layer);
		}
	}
	Bool cannotStand = FALSE;
	const Coord3D place = store->ringOn() ? ra3PlaceToReturnTo(obj, back.pos, back.layer, &cannotStand) : back.pos;
	if (cannotStand)
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);	// (7D42E0 E1: where it was, before it is put there)
	obj->setPosition(&place);
	if (cannotStand)
	{
		if (d->m_returnFX)
			SageFXList::doFXObj(d->m_returnFX, obj);
		return TRUE;
	}
	if (BodyModuleInterface *body = obj->getBodyModule())
		if (back.health > 0.0f && back.health != body->getHealth())
			body->internalChangeHealth(back.health - body->getHealth());
	if (AIUpdateInterface *ai = obj->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	if (d->m_returnFX)
		SageFXList::doFXObj(d->m_returnFX, obj);
	if (d->m_modifier.isNotEmpty())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			pool->add(d->m_modifier);
	if (ra3Restore)
		RA3SpecialAbilityUpdate::ra3GiveBackStored(obj);
	if (!store->ringOn())	// (7D42E0 E1: nothing empties the store)
		store->resetSnapshotsAndWake();
	return TRUE;
}
