// RA3RedAlertManagerOld.inl -- the end of RA3RedAlertManager.cpp: the threat and the red alert as they were before GGC_RA3_REDALERT_STEPS_OLD.

Int RA3RedAlertManager::threatLevelOld() const
{
	if (!m_template)
		return 0;
	const Real red = m_template->getRedAreaThreatThreshold();
	if (red > 0.0f && m_threat >= red)
		return 2;
	const Real orange = m_template->getOrangeAreaThreatThreshold();
	if (orange > 0.0f && m_threat >= orange)
		return 1;
	return 0;
}

void RA3RedAlertManager::setThreatOld(Real threat)
{
	if (threat < 0.0f)
		threat = 0.0f;
	if (m_template && m_template->getMaxAllowedThreat() > 0.0f && threat > m_template->getMaxAllowedThreat())
		threat = m_template->getMaxAllowedThreat();
	m_threat = threat;
}

void RA3RedAlertManager::updateOneSecondOld()
{
	if (m_template)
	{
		const Int level = threatLevelOld();
		m_threat -= m_template->getThreatDecayPerSecond(level);
		if (m_threat < 0.0f)
			m_threat = 0.0f;
	}

	if (m_redAlertStartFrame != 0 && m_template && TheGameLogic && !Sage::isUprisingData())	// (Uprising 85F120: no damage there)
	{
		const UnsignedInt increaseFrames = (UnsignedInt)REAL_TO_INT_FLOOR(m_template->getBuildingDamageIncreaseTime() * LOGICFRAMES_PER_SECOND);
		const Bool later = TheGameLogic->getFrame() - m_redAlertStartFrame >= increaseFrames;
		const Real damage = later ? m_template->getUpdatedBuildingDamagePerSecond() : m_template->getBuildingDamagePerSecond();
		if (damage > 0.0f)
		{
			std::vector<Object *> structures;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->getControllingPlayer() == m_owner && o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() &&
				    !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				{
					structures.push_back(o);
				}
			}
			for (size_t i = 0; i < structures.size(); ++i)
			{
				DamageInfo di;
				di.in.m_damageType = DAMAGE_UNRESISTABLE;
				di.in.m_deathType = DEATH_NORMAL;
				di.in.m_sourceID = INVALID_ID;
				di.in.m_amount = damage;
				structures[i]->attemptDamage(&di);
			}
		}
	}
}

void RA3RedAlertManager::activateRedAlertOld()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !m_owner || !m_template || m_redAlertStartFrame != 0 || !m_owner->isPlayableSide())
		return;

	m_redAlertStartFrame = (TheGameLogic && TheGameLogic->getFrame() > 0) ? TheGameLogic->getFrame() : 1;

	const Real recharge = getRedAlertModifier(SageAttributeModifierPool::RECHARGE_TIME);
	if (recharge != 1.0f && TheGameLogic)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() == m_owner)
			{
				for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
				{
					if (RA3SpecialPowerModule *spm = RA3SpecialPowerModule::fromBehavior(*m))
					{
						const UnsignedInt ready = spm->getReadyFrame();
						if (ready > now && ready != 0xFFFFFFFF)
							spm->setReadyFrame(now + (UnsignedInt)REAL_TO_INT_CEIL((ready - now) * recharge));
					}
				}
			}
		}
	}

	if (m_template->isShowAllUnitsAndStructures() && TheGameLogic)
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == m_owner)
				o->handlePartitionCellMaintenance();
	}

	const Player *local = rts::getObservedOrLocalPlayer();
	if (TheEva && local)
	{
		const Relationship r = local->getRelationship(m_owner->getDefaultTeam());
		RA3Eva::get()->playRA3(local == m_owner ? m_template->getEvaInitiateOwner()
		               : r == ALLIES ? m_template->getEvaInitiateAlly()
		               : r == ENEMIES ? m_template->getEvaInitiateEnemy()
		               : AsciiString::TheEmptyString);
	}
}
