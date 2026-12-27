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

// RA3InfiltratorContainOld.inl -- the end of RA3InfiltratorContain.cpp: a spy as he was before GGC_RA3_SPY_OLD: in the building for a frame, what he
// brings looked after by the building itself. Its onDelete and update still end what an older file has of that.

Bool RA3InfiltratorContain::isValidContainerForOld( const Object *obj, Bool checkCapacity ) const
{
	if (!isInfiltrator(obj))
		return FALSE;
	const Object *us = getObject();
	if (ra3InfiltrateContainExactOn() && ra3InfContainerParalyzed(us))
		return FALSE;
	return !us->isEffectivelyDead() && !us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !us->testStatus(OBJECT_STATUS_SOLD) &&
	       TheGameLogic->getFrame() >= m_blockedUntil && (!checkCapacity || getContainCount() == 0);
}

void RA3InfiltratorContain::updateOld()
{
	Object *us = getObject();
	ContainedItemsList::const_iterator it = getContainList().begin();
	while (it != getContainList().end())
	{
		Object *spy = *it;
		++it;
		Bool spyFlungKilled = FALSE;
		if (!us->isEffectivelyDead() && isInfiltrator(spy))
		{
			spyFlungKilled = infiltrate(spy, TRUE);
			// Trigger any additional matching sibling RA3InfiltratorContain modules on the same building
			for (ContainModuleInterface *c : us->getContains())
			{
				if (c == nullptr || c == this || !RA3OpenContain::isInfiltratorContain(c))
					continue;
				RA3InfiltratorContain *sib = static_cast<RA3InfiltratorContain *>(c);
				if (sib->isInfiltrator(spy) && TheGameLogic->getFrame() >= sib->m_blockedUntil)
				{
					if (sib->infiltrate(spy, FALSE))
						spyFlungKilled = TRUE;
				}
			}
		}
		if (!spyFlungKilled)
		{
			removeFromContain(spy);
			TheGameLogic->destroyObject(spy);
		}
	}
	if (!m_lasting.empty())
		updateInfiltrations();
}

Bool RA3InfiltratorContain::infiltrate( Object *spy, Bool playSharedFeedback )
{
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	Object *us = getObject();
	Player *victim = us->getControllingPlayer();
	Player *thief = spy->getControllingPlayer();
	if (!victim || !thief)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	m_blockedUntil = now + d->m_infiltrateBlocked;
	if (playSharedFeedback)
	{
		SageFXList::doFXObj(d->m_infiltrateFX, us);
		if (TheEva && TheGlobalData->m_ra3Only)
		{
			Player *local = rts::getObservedOrLocalPlayer();
			if (local == thief)
				RA3Eva::get()->playRA3(d->m_evaInfiltrating);
			else if (local == victim)
				RA3Eva::get()->playRA3(d->m_evaInfiltrated);
		}
	}
	if (RA3WeaponStatuses::engineStatuses())
		for (const AsciiString &st : d->m_infiltrateStatus)
			RA3WeaponStatuses::set(us, st.str(), TRUE);

	Bool spyFlungKilled = FALSE;
	applySingleEffect(spy, spyFlungKilled);
	if (!m_lasting.empty())
		updateInfiltrations();
	return spyFlungKilled;
}

/// 0x7B4770: Amount seconds for each unit of energy the building makes (not the EnergyDisabler's own lifetime, which it sets)
UnsignedInt RA3InfiltratorContain::energyFrames() const
{
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INFILTRATE_ENERGY_OLD");
	if (old != nullptr && old[0] == '1')
		return std::max(d->m_duration, 1u);
	const Int seconds = (Int)(RA3GameObjectTemplate::of(getObject()->getTemplate()).getEnergyProduction() * d->m_amount);
	return std::max(seconds, 0) * LOGICFRAMES_PER_SECOND + (seconds <= 0 ? 1u : 0u);
}

Bool RA3InfiltratorContain::applySingleEffect( Object *spy, Bool &spyFlungKilled )
{
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	Object *us = getObject();
	Player *victim = us->getControllingPlayer();
	Player *thief = spy->getControllingPlayer();
	if (!victim || !thief)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	auto his = [&](const WeaponObjectFilter &f, Bool structures, std::vector<Object *> &out)
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == victim && !o->isEffectivelyDead() && o->isKindOf(KINDOF_STRUCTURE) == structures &&
			    f.isSet() && f.matches(o, us))
				out.push_back(o);
	};

	Lasting l;
	l.spy = thief->getPlayerIndex();
	l.victim = victim->getPlayerIndex();
	l.end = d->m_forever ? 0 : now + d->m_duration;
	l.unitEnd = now + d->m_unitDuration;
	switch (d->m_effect)
	{
		case RA3InfiltratorContainModuleData::RADAR_FREEZE:
			RA3Player::of(victim)->freezeRA3Radar(TRUE);
			m_lasting.push_back(l);
			break;
		case RA3InfiltratorContainModuleData::DISABLE:
			us->setDisabledUntil(DISABLED_HACKED, now + std::max(d->m_duration, 1u));
			break;
		case RA3InfiltratorContainModuleData::STEAL_MONEY:
		{
			const UnsignedInt has = victim->getMoney()->countMoney();
			UnsignedInt take = d->m_amount >= 1.0f ? std::min(has, (UnsignedInt)d->m_amount) : (UnsignedInt)(has * std::max(d->m_amount, 0.0f));
			take = victim->getMoney()->withdraw(take);
			thief->getMoney()->deposit(take);
			break;
		}
		case RA3InfiltratorContainModuleData::VISION:
			us->setVisionSpied(TRUE, l.spy);
			RA3Scripts::setBuildingState(us, "INFILTRATED_VISION", d->m_forever ? 0 : std::max(d->m_duration, 1u));		// 0x7508C0
			l.spied.push_back(us->getID());
			m_lasting.push_back(l);
			break;
		case RA3InfiltratorContainModuleData::ENERGY:
		{
			std::vector<Object *> plants;
			his(d->m_structures, TRUE, plants);
			const UnsignedInt frames = energyFrames();
			RA3Scripts::setBuildingState(us, "INFILTRATED_ENERGY", frames);
			for (Object *o : plants)
			{
				o->setDisabledUntil(DISABLED_HACKED, now + frames);
				RA3Scripts::setBuildingState(o, "INFILTRATED_ENERGY", frames);
			}
			break;
		}
		case RA3InfiltratorContainModuleData::RESET:
			for (BehaviorModule **m = us->getBehaviorModules(); *m; ++m)
				if (RA3SpecialPowerModule *sp = RA3SpecialPowerModule::fromBehavior(*m))
					sp->startPowerRecharge();
			break;
		case RA3InfiltratorContainModuleData::VISION_UNITS:
			m_lasting.push_back(l);
			m_nextScan = now;
			break;
		case RA3InfiltratorContainModuleData::PARALYZE:
		{
			std::vector<Object *> units;
			his(d->m_units, FALSE, units);
			for (Object *o : units)
				o->setDisabledUntil(DISABLED_PARALYZED, now + std::max(d->m_duration, 1u));
			RA3Player::of(victim)->addLastingParalysis(us, &d->m_units, now + std::max(d->m_duration, 1u));	// (7B4480 -> 850D40)
			break;
		}
		case RA3InfiltratorContainModuleData::KILL:
			if (ra3InfiltrateContainExactOn())
			{
				if (!spyFlungKilled)
				{
					if (spy->getContainedBy() == us)
						us->findContainingModule(spy)->removeFromContain(spy);
					spyFlungKilled = TRUE;
				}
				DamageInfo killInfo;
				killInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
				killInfo.in.m_deathType = DEATH_NORMAL;
				killInfo.in.m_sourceID = us->getID();
				killInfo.in.m_amount = spy->getBodyModule() ? spy->getBodyModule()->getMaxHealth() : HUGE_DAMAGE_AMOUNT;
				killInfo.in.m_kill = TRUE;
				spy->attemptDamage(&killInfo);
				if (RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(spy))
				{
					const Real rx = GameLogicRandomValueReal(-1.0f, 1.0f);
					const Real ry = GameLogicRandomValueReal(-1.0f, 1.0f);
					const Real lenSq = rx * rx + ry * ry + 1.0f;
					const Real invLen = lenSq == 0.0f ? 0.0f : 1.0f / sqrtf(lenSq);
					Coord3D vel;
					vel.x = d->m_amount * (rx * invLen);
					vel.y = d->m_amount * (ry * invLen);
					vel.z = d->m_amount * invLen;
					spy->setPosition(us->getPosition());
					// (7A54D0 -> 771420) thrown by that velocity
					physics->ra3LaunchWithVelocity(vel, nullptr, nullptr, FALSE);
				}
			}
			else
			{
				us->kill();
			}
			break;
	}
	return spyFlungKilled;
}

void RA3InfiltratorContain::updateInfiltrations()
{
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool scan = now >= m_nextScan;
	if (scan)
		m_nextScan = now + 5;
	for (size_t i = 0; i < m_lasting.size();)
	{
		Lasting &l = m_lasting[i];
		if (l.end != 0 && now >= l.end)
		{
			endInfiltration(i);
			continue;
		}
		Player *victim = ThePlayerList->getNthPlayer(l.victim);
		if (scan && victim && d->m_effect == RA3InfiltratorContainModuleData::VISION_UNITS)
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->getControllingPlayer() != victim || o->isEffectivelyDead())
					continue;
				const Bool structure = o->isKindOf(KINDOF_STRUCTURE);
				const WeaponObjectFilter &f = structure ? d->m_structures : d->m_units;
				if (!f.isSet() || !f.matches(o, getObject()) || (!structure && now >= l.unitEnd))
					continue;
				if (std::find(l.spied.begin(), l.spied.end(), o->getID()) == l.spied.end())
				{
					o->setVisionSpied(TRUE, l.spy);
					l.spied.push_back(o->getID());
				}
			}
		++i;
	}
}

void RA3InfiltratorContain::endInfiltration( size_t i )
{
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	const Lasting l = m_lasting[i];
	m_lasting.erase(m_lasting.begin() + i);
	if (d->m_effect == RA3InfiltratorContainModuleData::RADAR_FREEZE)
		if (Player *victim = ThePlayerList->getNthPlayer(l.victim))
			RA3Player::of(victim)->freezeRA3Radar(FALSE);
	for (ObjectID id : l.spied)
		if (Object *o = TheGameLogic->findObjectByID(id))
			o->setVisionSpied(FALSE, l.spy);
}
