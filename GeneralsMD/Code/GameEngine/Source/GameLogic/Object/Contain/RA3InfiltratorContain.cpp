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

#include "PreRTS.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/Module/RA3InfiltratorContain.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/Xfer.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>
#include <cmath>

namespace
{
const char *const InfiltrateEffectNames[] = {"RADAR_FREEZE", "DISABLE", "STEAL_MONEY", "VISION", "ENERGY", "RESET",
                                             "VISION_UNITS", "PARALYZE", "KILL", nullptr};

void parseInfFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

void parseInfEva(INI *ini, void *instance, void *, const void *)
{
	RA3InfiltratorContainModuleData *d = static_cast<RA3InfiltratorContainModuleData *>(instance);
	const char *a = ini->getNextTokenOrNull();
	const char *b = a ? ini->getNextTokenOrNull() : nullptr;
	d->m_evaInfiltrating = a && strcmp(a, "-") != 0 ? a : "";
	d->m_evaInfiltrated = b && strcmp(b, "-") != 0 ? b : "";
}

void parseInfDuration(INI *ini, void *instance, void *, const void *userData)
{
	RA3InfiltratorContainModuleData *d = static_cast<RA3InfiltratorContainModuleData *>(instance);
	const Int ms = INI::scanInt(ini->getNextToken());
	const UnsignedInt frames = ms > 0 ? (UnsignedInt)ceilf(ms * LOGICFRAMES_PER_SECOND / 1000.0f) : 0;
	if (userData)
		d->m_unitDuration = frames;
	else
	{
		d->m_duration = frames;
		d->m_forever = ms < 0;
	}
}

Bool ra3InfContainerParalyzed(const Object *us)
{
	if (us == nullptr)
		return FALSE;
	return us->isDisabledByType(DISABLED_PARALYZED) ||
	       (RA3ObjectExtension::freezeTypeOn() && us->isDisabledByType(DISABLED_SUBDUED)) ||
	       RA3WeaponStatuses::isOn(us, "USER_PARALYZED");
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3InfiltratorContainModuleData::RA3InfiltratorContainModuleData()
{
	m_containMax = 1;
	const char *pipsOld = GGC_LOGIC_ENV("GGC_RA3_CONTAIN_PIPS_REPAIR_ANCHOR_OLD");
	if (!(pipsOld && pipsOld[0] == '1'))
		m_showPips = FALSE;
}

void RA3InfiltratorContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3OpenContainModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "InfiltratorFilter", parseInfFilter, nullptr, offsetof(RA3InfiltratorContainModuleData, m_infiltratorFilter) },
		{ "InfiltrateBlocked", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3InfiltratorContainModuleData, m_infiltrateBlocked) },
		{ "InfiltrateFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3InfiltratorContainModuleData, m_infiltrateFX) },
		{ "InfiltrateEva", parseInfEva, nullptr, 0 },
		{ "Infiltrate", INI::parseIndexList, InfiltrateEffectNames, offsetof(RA3InfiltratorContainModuleData, m_effect) },
		{ "InfiltrateDuration", parseInfDuration, nullptr, 0 },
		{ "InfiltrateUnitDuration", parseInfDuration, (const void *)1, 0 },
		{ "InfiltrateAmount", INI::parseReal, nullptr, offsetof(RA3InfiltratorContainModuleData, m_amount) },
		{ "InfiltrateUnits", parseInfFilter, nullptr, offsetof(RA3InfiltratorContainModuleData, m_units) },
		{ "InfiltrateStructures", parseInfFilter, nullptr, offsetof(RA3InfiltratorContainModuleData, m_structures) },
		{ "InfiltrateStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3InfiltratorContainModuleData, m_infiltrateStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3InfiltratorContain::RA3InfiltratorContain( Thing *thing, const ModuleData *moduleData )
	: RA3OpenContain( thing, moduleData ), m_blockedUntil(0), m_nextScan(0)
{
}

RA3InfiltratorContain::~RA3InfiltratorContain() {}

Bool RA3InfiltratorContain::ra3InfiltrateContainExactOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INFILTRATE_CONTAIN_EXACT_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3InfiltratorContain::isInfiltrator( const Object *obj ) const
{
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	return obj && d->m_infiltratorFilter.isSet() && d->m_infiltratorFilter.matches(obj, getObject()) &&
	       obj->getControllingPlayer() != getObject()->getControllingPlayer() && obj->getRelationship(getObject()) == ENEMIES;
}

Int RA3InfiltratorContain::getInfiltratorEffectFor( const Object *obj ) const
{
	if (!isInfiltrator(obj))
		return -1;
	const Object *us = getObject();
	if (!us || us->isEffectivelyDead() || us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || us->testStatus(OBJECT_STATUS_SOLD))
		return -1;
	if (ra3InfiltrateContainExactOn() && ra3InfContainerParalyzed(us))
		return -1;
	return getRA3InfiltratorContainModuleData()->m_effect;
}

Bool RA3InfiltratorContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (!isInfiltrator(obj))
		return FALSE;
	const Object *us = getObject();
	if (ra3InfiltrateContainExactOn() && ra3InfContainerParalyzed(us))
		return FALSE;
	return !us->isEffectivelyDead() && !us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !us->testStatus(OBJECT_STATUS_SOLD) &&
	       TheGameLogic->getFrame() >= m_blockedUntil && (!checkCapacity || getContainCount() == 0);
}

UpdateSleepTime RA3InfiltratorContain::update()
{
	RA3OpenContain::update();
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
	return UPDATE_SLEEP_NONE;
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
				if (PhysicsBehavior *physics = spy->getPhysics())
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
					RA3PhysicsBehavior *ra3Phys = RA3PhysicsBehavior::of(spy);
					if (ra3Phys != nullptr && RA3PhysicsBehavior::ra3Ballistic(spy))
						ra3Phys->ra3LaunchWithVelocity(vel, nullptr, nullptr, FALSE);
					else
					{
						physics->addVelocityTo(&vel);
						Coord3D none;
						none.zero();
						physics->applyForce(&none);
						physics->setAllowToFall(TRUE);
					}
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

/// 0x750E00: whoever takes it has none of it
void RA3InfiltratorContain::onCapture( Player *oldOwner, Player *newOwner )
{
	RA3OpenContain::onCapture( oldOwner, newOwner );
	RA3Scripts::clearBuildingStates( getObject() );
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

void RA3InfiltratorContain::onDelete()
{
	while (!m_lasting.empty())
		endInfiltration(m_lasting.size() - 1);
	RA3OpenContain::onDelete();
}

void RA3InfiltratorContain::crc( Xfer *xfer ) { RA3OpenContain::crc( xfer ); }

void RA3InfiltratorContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3OpenContain::xfer( xfer );
	xfer->xferUnsignedInt( &m_blockedUntil );
	xfer->xferUnsignedInt( &m_nextScan );
	UnsignedShort n = (UnsignedShort)m_lasting.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_lasting.resize(n);
	for (Lasting &l : m_lasting)
	{
		xfer->xferInt( &l.spy );
		xfer->xferInt( &l.victim );
		xfer->xferUnsignedInt( &l.end );
		xfer->xferUnsignedInt( &l.unitEnd );
		UnsignedShort c = (UnsignedShort)l.spied.size();
		xfer->xferUnsignedShort( &c );
		if (xfer->getXferMode() == XFER_LOAD)
			l.spied.resize(c);
		for (ObjectID &id : l.spied)
			xfer->xferObjectID( &id );
	}
}

void RA3InfiltratorContain::loadPostProcess() { RA3OpenContain::loadPostProcess(); }
