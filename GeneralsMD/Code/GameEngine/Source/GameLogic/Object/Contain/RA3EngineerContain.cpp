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

// RA3EngineerContain.cpp -- Red Alert 3's EngineerContain: engineers capture and repair buildings (RA3EngineerContain.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3EngineerContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "Common/GlobalData.h"    // OpenCNC (rules 4, E216 12-08, 9-3 SLAUGHTER: m_ra3Only)
#include "Common/LogicSwitch.h"    // (E216: GGC_RA3_SLAUGHTER_OLD)
#include "GameLogic/AIPathfind.h"    // (E216: Pathfinder::ra3Rules4Game)
#include "GameLogic/ExperienceTracker.h"    // (E216: the building's experience)
#include "GameLogic/Module/RA3AttributeModifierPool.h"    // (E216: the PRODUCTION fold)
#include <cmath>    // (E216: ceilf)
#include <cstdio>    // (E216: GGC_RA3_SLAUGHTER_LOG)
#include <cstdlib>

#include <algorithm>

namespace
{
const char *const InfiltrateEffectNames[] = {"RADAR_FREEZE", "DISABLE", "STEAL_MONEY", "VISION", "ENERGY", "RESET",
                                             "VISION_UNITS", "PARALYZE", "KILL", nullptr};

void parseInfiltratorFilter(INI *ini, void *instance, void *, const void *)
{
	static_cast<RA3EngineerContainModuleData *>(instance)->m_infiltratorFilter.parse(ini);
}

void parseInfiltrateEva(INI *ini, void *instance, void *, const void *)
{
	RA3EngineerContainModuleData *d = static_cast<RA3EngineerContainModuleData *>(instance);
	const char *a = ini->getNextTokenOrNull();
	const char *b = a ? ini->getNextTokenOrNull() : nullptr;
	d->m_evaInfiltrating = a && strcmp(a, "-") != 0 ? a : "";
	d->m_evaInfiltrated = b && strcmp(b, "-") != 0 ? b : "";
}

void parseInfiltrate(INI *ini, void *instance, void *, const void *)
{
	RA3EngineerContainModuleData *d = static_cast<RA3EngineerContainModuleData *>(instance);
	RA3EngineerContainModuleData::Infiltration e;
	e.effect = INI::scanIndexList(ini->getNextToken(), InfiltrateEffectNames);
	d->m_infiltrations.push_back(e);
}

/// the effect the field is for: the last Infiltrate
RA3EngineerContainModuleData::Infiltration &lastInfiltration(INI *ini, void *instance)
{
	RA3EngineerContainModuleData *d = static_cast<RA3EngineerContainModuleData *>(instance);
	if (d->m_infiltrations.empty())
		throw INI_INVALID_DATA;
	(void)ini;
	return d->m_infiltrations.back();
}

void parseInfiltrateDuration(INI *ini, void *instance, void *, const void *userData)
{
	RA3EngineerContainModuleData::Infiltration &e = lastInfiltration(ini, instance);
	const Int ms = INI::scanInt(ini->getNextToken());
	const UnsignedInt frames = ms > 0 ? (UnsignedInt)ceilf(ms * LOGICFRAMES_PER_SECOND / 1000.0f) : 0;
	if (userData)
		e.unitDuration = frames;
	else
	{
		e.duration = frames;
		e.forever = ms < 0;
	}
}

void parseInfiltrateAmount(INI *ini, void *instance, void *, const void *)
{
	lastInfiltration(ini, instance).amount = INI::scanReal(ini->getNextToken());
}

void parseInfiltrateFilter(INI *ini, void *instance, void *, const void *userData)
{
	RA3EngineerContainModuleData::Infiltration &e = lastInfiltration(ini, instance);
	(userData ? e.structures : e.units).parse(ini);
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3EngineerContainModuleData::RA3EngineerContainModuleData() : m_fxForCapture(nullptr), m_fxForRepair(nullptr),
	m_infiltrateBlocked(0), m_infiltrateFX(nullptr)
{
	m_containMax = 1;
	// Retail 0x007DFDA0: EngineerContain / InfiltratorContain are BehaviorModules (not OpenContain) and never have ShowPips.
	const char *pipsOld = GGC_LOGIC_ENV("GGC_RA3_CONTAIN_PIPS_REPAIR_ANCHOR_OLD");
	if (!(pipsOld && pipsOld[0] == '1'))
		m_ra3ShowPips = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3EngineerContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	OpenContainModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "FXForCapture", INI::parseFXList, nullptr, offsetof(RA3EngineerContainModuleData, m_fxForCapture) },
		{ "FXForRepair", INI::parseFXList, nullptr, offsetof(RA3EngineerContainModuleData, m_fxForRepair) },
		{ "EvaForCapture", INI::parseAsciiString, nullptr, offsetof(RA3EngineerContainModuleData, m_evaForCapture) },
		{ "EvaForRepair", INI::parseAsciiString, nullptr, offsetof(RA3EngineerContainModuleData, m_evaForRepair) },
		{ "InfiltratorFilter", parseInfiltratorFilter, nullptr, 0 },
		{ "InfiltrateBlocked", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3EngineerContainModuleData, m_infiltrateBlocked) },
		{ "InfiltrateFX", INI::parseFXList, nullptr, offsetof(RA3EngineerContainModuleData, m_infiltrateFX) },
		{ "InfiltrateEva", parseInfiltrateEva, nullptr, 0 },
		{ "Infiltrate", parseInfiltrate, nullptr, 0 },
		{ "InfiltrateDuration", parseInfiltrateDuration, nullptr, 0 },
		{ "InfiltrateUnitDuration", parseInfiltrateDuration, (const void *)1, 0 },
		{ "InfiltrateAmount", parseInfiltrateAmount, nullptr, 0 },
		{ "InfiltrateUnits", parseInfiltrateFilter, nullptr, 0 },
		{ "InfiltrateStructures", parseInfiltrateFilter, (const void *)1, 0 },
		{ "CaptureStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3EngineerContainModuleData, m_captureStatus) },
		{ "InfiltrateStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3EngineerContainModuleData, m_infiltrateStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3EngineerContain::RA3EngineerContain( Thing *thing, const ModuleData *moduleData ) : OpenContain( thing, moduleData ),
	m_blockedUntil(0), m_nextScan(0)
{
}

//-------------------------------------------------------------------------------------------------
RA3EngineerContain::~RA3EngineerContain()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3EngineerContain::isFriendly( const Object *engineer ) const
{
	const Object *us = getObject();
	return engineer->getControllingPlayer() == us->getControllingPlayer() || engineer->getRelationship(us) == ALLIES;
}

//-------------------------------------------------------------------------------------------------
/** Who may get in: whom the PassengerFilter takes; one at a time; not into a building going up, sold or dead; for his
	* own side's only a damaged one. */
//-------------------------------------------------------------------------------------------------
Bool RA3EngineerContain::isInfiltrator( const Object *obj ) const
{
	const RA3EngineerContainModuleData *d = getRA3EngineerContainModuleData();
	return obj && !d->m_infiltrations.empty() && d->m_infiltratorFilter.isSet() && d->m_infiltratorFilter.matches(obj, getObject()) &&
	       obj->getControllingPlayer() != getObject()->getControllingPlayer() && obj->getRelationship(getObject()) == ENEMIES;
}

//-------------------------------------------------------------------------------------------------
Bool RA3EngineerContain::ra3InfiltrateContainExactOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INFILTRATE_CONTAIN_EXACT_OLD");
	return !(old != nullptr && old[0] == '1');
}

static Bool ra3ContainerUserParalyzed(const Object *us)
{
	if (us == nullptr)
		return FALSE;
	return us->isDisabledByType(DISABLED_PARALYZED) ||
	       (Object::ra3FreezeTypeOn() && us->isDisabledByType(DISABLED_SUBDUED)) ||
	       RA3WeaponStatuses::isOn(us, "USER_PARALYZED");
}

//-------------------------------------------------------------------------------------------------
Int RA3EngineerContain::getInfiltratorEffectFor( const Object *obj ) const
{
	if (!isInfiltrator(obj))
		return -1;
	const Object *us = getObject();
	if (!us || us->isEffectivelyDead() || us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || us->testStatus(OBJECT_STATUS_SOLD))
		return -1;
	if (ra3InfiltrateContainExactOn() && ra3ContainerUserParalyzed(us))
		return -1;
	const RA3EngineerContainModuleData *d = getRA3EngineerContainModuleData();
	return d->m_infiltrations.empty() ? -1 : d->m_infiltrations.front().effect;
}

//-------------------------------------------------------------------------------------------------
Bool RA3EngineerContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	const Bool exactOn = ra3InfiltrateContainExactOn();
	// (R6.9 (2)) a spy: into an enemy's building that is up, not just infiltrated (InfiltrateBlocked)
	if (isInfiltrator(obj))
	{
		const Object *us = getObject();
		if (exactOn && ra3ContainerUserParalyzed(us))
			return FALSE;
		return !us->isEffectivelyDead() && !us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !us->testStatus(OBJECT_STATUS_SOLD) &&
		       TheGameLogic->getFrame() >= m_blockedUntil && (!checkCapacity || getContainCount() == 0);
	}
	if (!obj || !OpenContain::isValidContainerFor(obj, checkCapacity))
		return FALSE;
	const Object *us = getObject();
	if (us->isEffectivelyDead() || us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || us->testStatus(OBJECT_STATUS_SOLD))
		return FALSE;
	if (exactOn && (ra3ContainerUserParalyzed(us) ||
	                RA3WeaponStatuses::isOn(obj, "CLONED") ||
	                RA3WeaponStatuses::isOn(obj, "OUT_OF_PHASE")))
		return FALSE;
	if (checkCapacity && getContainCount() > 0)
		return FALSE;
	// (bridges, commit 5) a Red Alert 3 bridge's gatehouse (750290): any engineer its filter takes, whoever's he is, only
	// while the bridge needs repairing (72B150); else not (test15: the original UI gives no enter cursor, E3; IDA round
	// 21 reader C, 21.8.1: 7673A0's 750290 says yes only while 72B150 does, E1)
	if (const RA3BridgeBuilderBehavior *bridge = RA3BridgeBuilderBehavior::gateOf(us))
		return bridge->needsRepair();
	if (isFriendly(obj))
	{
		const BodyModuleInterface *body = us->getBodyModule();
		return body && body->getHealth() < body->getMaxHealth();
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The engineers that got in do their work and are used up. */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3EngineerContain::update()
{
	OpenContain::update();
	Object *us = getObject();
	const RA3EngineerContainModuleData *d = getRA3EngineerContainModuleData();
	ContainedItemsList::const_iterator it = getContainList().begin();
	// (bridges, commit 5) a Red Alert 3 bridge's gatehouse: the engineers repair the bridge (7C5990, 7A50F0, 7A04C0)
	RA3BridgeBuilderBehavior *bridge = RA3BridgeBuilderBehavior::gateOf(us);
	while (it != getContainList().end())
	{
		Object *engineer = *it;
		++it;
		// (bridges, commit 5) the bridge repaired at once (7A04C0), the FX and announcement a repair's, the engineer used
		// up; no money either way (test13's T9, T11). Not needed any more (repaired meanwhile): he comes out (750290: 0)
		if (bridge != nullptr)
		{
			if (bridge->needsRepair())
			{
				bridge->repair();
				FXList::doFXObj(d->m_fxForRepair, us);
				if (TheEva && TheGlobalData->m_ra3Only && engineer->getControllingPlayer() == rts::getObservedOrLocalPlayer())
					TheEva->playRA3(d->m_evaForRepair);
				removeFromContain(engineer);
				TheGameLogic->destroyObject(engineer);
			}
			else
				removeFromContain(engineer);
			continue;
		}
		Bool spyFlungKilled = FALSE;
		if (!us->isEffectivelyDead() && isInfiltrator(engineer))
			spyFlungKilled = infiltrate(engineer);
		else if (!us->isEffectivelyDead())
		{
			if (isFriendly(engineer))
			{
				if (BodyModuleInterface *body = us->getBodyModule())
				{
					DamageInfo heal;
					heal.in.m_damageType = DAMAGE_HEALING;
					heal.in.m_deathType = DEATH_NONE;
					heal.in.m_sourceID = engineer->getID();
					heal.in.m_amount = body->getMaxHealth();
					body->attemptHealing(&heal);
				}
				FXList::doFXObj(d->m_fxForRepair, us);
				if (TheEva && TheGlobalData->m_ra3Only && engineer->getControllingPlayer() == rts::getObservedOrLocalPlayer())
					TheEva->playRA3(d->m_evaForRepair);
			}
			else if (Player *p = engineer->getControllingPlayer())
			{
				Player *was = us->getControllingPlayer();
				us->defect(p->getDefaultTeam(), 0);
				FXList::doFXObj(d->m_fxForCapture, us);
				// (R11.1 (2)) its ObjectStatusToSet (NO_REFUND)
				if (RA3WeaponStatuses::engineStatuses())
					for (const AsciiString &st : d->m_captureStatus)
						RA3WeaponStatuses::set(us, st.str(), TRUE);
				// (R6.9 (4)) the announcer: "hospital captured" to the new owner, "building stolen" to the old one
				if (TheEva && TheGlobalData->m_ra3Only)
				{
					const Player *local = rts::getObservedOrLocalPlayer();
					if (local == p)
					{
						if (us->getTemplate()->hasRA3Eva("defectingTowards"))
							TheEva->playRA3Of(us->getTemplate(), "defectingTowards", nullptr);
						else
							TheEva->playRA3(d->m_evaForCapture);
					}
					else if (local == was)
						TheEva->playRA3Of(us->getTemplate(), "defectingAway", nullptr);
				}
			}
		}
		if (!spyFlungKilled)
		{
			removeFromContain(engineer);
			TheGameLogic->destroyObject(engineer);
		}
	}
	if (!m_lasting.empty())
		updateInfiltrations();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (R6.9 (2)) What the spy's getting in does to the building's player (RA3EngineerContain.h) */
//-------------------------------------------------------------------------------------------------
Bool RA3EngineerContain::infiltrate( Object *spy )
{
	const RA3EngineerContainModuleData *d = getRA3EngineerContainModuleData();
	Object *us = getObject();
	Player *victim = us->getControllingPlayer();
	Player *thief = spy->getControllingPlayer();
	if (!victim || !thief)
		return FALSE;
	Bool spyFlungKilled = FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	m_blockedUntil = now + d->m_infiltrateBlocked;
	FXList::doFXObj(d->m_infiltrateFX, us);
	// (R11.1 (2)) its ObjectStatusToSet (NO_REFUND)
	if (RA3WeaponStatuses::engineStatuses())
		for (const AsciiString &st : d->m_infiltrateStatus)
			RA3WeaponStatuses::set(us, st.str(), TRUE);
	if (TheEva && TheGlobalData->m_ra3Only)
	{
		Player *local = rts::getObservedOrLocalPlayer();
		if (local == thief)
			TheEva->playRA3(d->m_evaInfiltrating);
		else if (local == victim)
			TheEva->playRA3(d->m_evaInfiltrated);
	}
	// what of his it touches (his objects that a filter takes)
	auto his = [&](const WeaponObjectFilter &f, Bool structures, std::vector<Object *> &out)
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == victim && !o->isEffectivelyDead() && o->isKindOf(KINDOF_STRUCTURE) == structures &&
			    f.isSet() && f.matches(o, us))
				out.push_back(o);
	};
	for (size_t i = 0; i < d->m_infiltrations.size(); ++i)
	{
		const RA3EngineerContainModuleData::Infiltration &e = d->m_infiltrations[i];
		Lasting l;
		l.entry = (Int)i;
		l.spy = thief->getPlayerIndex();
		l.victim = victim->getPlayerIndex();
		l.end = e.forever ? 0 : now + e.duration;
		l.unitEnd = now + e.unitDuration;
		switch (e.effect)
		{
			case RA3EngineerContainModuleData::RADAR_FREEZE:
				victim->freezeRA3Radar(TRUE);
				m_lasting.push_back(l);
				break;
			case RA3EngineerContainModuleData::DISABLE:
				us->setDisabledUntil(DISABLED_HACKED, now + std::max(e.duration, 1u));
				break;
			case RA3EngineerContainModuleData::STEAL_MONEY:
			{
				const UnsignedInt has = victim->getMoney()->countMoney();
				UnsignedInt take = e.amount >= 1.0f ? std::min(has, (UnsignedInt)e.amount) : (UnsignedInt)(has * std::max(e.amount, 0.0f));
				take = victim->getMoney()->withdraw(take);
				thief->getMoney()->deposit(take);
				break;
			}
			case RA3EngineerContainModuleData::VISION:
				us->setVisionSpied(TRUE, l.spy);
				l.spied.push_back(us->getID());
				m_lasting.push_back(l);
				break;
			case RA3EngineerContainModuleData::ENERGY:
			{
				std::vector<Object *> plants;
				his(e.structures, TRUE, plants);
				for (Object *o : plants)
					o->setDisabledUntil(DISABLED_HACKED, now + std::max(e.duration, 1u));
				break;
			}
			case RA3EngineerContainModuleData::RESET:
				for (BehaviorModule **m = us->getBehaviorModules(); *m; ++m)
					if (SpecialPowerModuleInterface *sp = (*m)->getSpecialPower())
						sp->startPowerRecharge();
				break;
			case RA3EngineerContainModuleData::VISION_UNITS:
				m_lasting.push_back(l);
				m_nextScan = now;
				break;
			case RA3EngineerContainModuleData::PARALYZE:
			{
				std::vector<Object *> units;
				his(e.units, FALSE, units);
				for (Object *o : units)
					o->setDisabledUntil(DISABLED_PARALYZED, now + std::max(e.duration, 1u));
				break;
			}
			case RA3EngineerContainModuleData::KILL:
				if (ra3InfiltrateContainExactOn())
				{
					// OpenCNC (Route 1 Batch R1-3, 0x7C5E20 case 8 -> 0x7A54D0, E1 + E2: SovietCrane InfiltratorContainKill Amount=1.5)
					// kills and flings the infiltrating spy (NOT the host building) and skips destroyObject so the body flies out.
					if (!spyFlungKilled)
					{
						removeFromContain(spy);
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
						vel.x = e.amount * (rx * invLen);
						vel.y = e.amount * (ry * invLen);
						vel.z = e.amount * invLen;
						spy->setPosition(us->getPosition());
						if (PhysicsBehavior::ra3Ballistic(spy))
						{
							physics->ra3LaunchWithVelocity(vel, nullptr, nullptr, FALSE);
						}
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
	}
	if (!m_lasting.empty())
		updateInfiltrations();
	return spyFlungKilled;
}

//-------------------------------------------------------------------------------------------------
/** (R6.9 (2)) The effects that last: VISION_UNITS takes in what is new (every 5 frames); each ends in its time */
//-------------------------------------------------------------------------------------------------
void RA3EngineerContain::updateInfiltrations()
{
	const RA3EngineerContainModuleData *d = getRA3EngineerContainModuleData();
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
		const RA3EngineerContainModuleData::Infiltration *e = l.entry < (Int)d->m_infiltrations.size() ? &d->m_infiltrations[l.entry] : nullptr;
		Player *victim = ThePlayerList->getNthPlayer(l.victim);
		if (scan && e && victim && e->effect == RA3EngineerContainModuleData::VISION_UNITS)
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->getControllingPlayer() != victim || o->isEffectivelyDead())
					continue;
				const Bool structure = o->isKindOf(KINDOF_STRUCTURE);
				const WeaponObjectFilter &f = structure ? e->structures : e->units;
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

//-------------------------------------------------------------------------------------------------
void RA3EngineerContain::endInfiltration( size_t i )
{
	const RA3EngineerContainModuleData *d = getRA3EngineerContainModuleData();
	const Lasting l = m_lasting[i];
	m_lasting.erase(m_lasting.begin() + i);
	const RA3EngineerContainModuleData::Infiltration *e = l.entry < (Int)d->m_infiltrations.size() ? &d->m_infiltrations[l.entry] : nullptr;
	if (e && e->effect == RA3EngineerContainModuleData::RADAR_FREEZE)
		if (Player *victim = ThePlayerList->getNthPlayer(l.victim))
			victim->freezeRA3Radar(FALSE);
	for (ObjectID id : l.spied)
		if (Object *o = TheGameLogic->findObjectByID(id))
			o->setVisionSpied(FALSE, l.spy);
}

//-------------------------------------------------------------------------------------------------
void RA3EngineerContain::onDelete()
{
	// what it still does ends with it
	while (!m_lasting.empty())
		endInfiltration(m_lasting.size() - 1);
	OpenContain::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3EngineerContain::crc( Xfer *xfer )
{
	OpenContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (R6.9 (2)) the infiltrations */
void RA3EngineerContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	OpenContain::xfer( xfer );
	if (version < 2)
		return;
	xfer->xferUnsignedInt( &m_blockedUntil );
	xfer->xferUnsignedInt( &m_nextScan );
	UnsignedShort n = (UnsignedShort)m_lasting.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_lasting.resize(n);
	for (Lasting &l : m_lasting)
	{
		xfer->xferInt( &l.entry );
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

//-------------------------------------------------------------------------------------------------
void RA3EngineerContain::loadPostProcess()
{
	OpenContain::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E216 12-08, the 12-07 order's 9-3 SLAUGHTER: R48B-11) RA3SlaughterContain: Red Alert 3's SlaughterHordeContain with
// the EngineerContain (RA3EngineerContain.h)
//-------------------------------------------------------------------------------------------------
namespace
{
void parseSlaughterFilter(INI *ini, void *instance, void *, const void *)
{
	static_cast<RA3SlaughterContainModuleData *>(instance)->m_slaughterFilter.parse(ini);
}

/// GGC_RA3_SLAUGHTER_LOG=1: [ra3slaughter] lines (prints only)
Bool slaughterLog()
{
	static const Bool on = getenv("GGC_RA3_SLAUGHTER_LOG") != nullptr && getenv("GGC_RA3_SLAUGHTER_LOG")[0] == '1';
	return on;
}

/// OpenCNC (rules 4, E241 12-13, the third cycle's group 2 no. 15 SLAUGHTER_FROZEN: R50-61 / R50-23; 750090's 7500A7-7500B3, E2: the
/// container's object disabled by any type (its +0x26C) -> nothing added; t50a c-c, E3: no enter command while the crane was frozen)
/// GGC_RA3_SLAUGHTER_FROZEN_OLD: a disabled crane takes no vehicle (RA3SlaughterContain::isValidContainerFor / addToContain). =1: the HEAD's
Bool slaughterFrozenOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SLAUGHTER_FROZEN_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3SlaughterContainModuleData::RA3SlaughterContainModuleData() : m_cashBackPercent(0.0f), m_slaughterFX(nullptr)
{
}

//-------------------------------------------------------------------------------------------------
void RA3SlaughterContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3EngineerContainModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3SlaughterFilter", parseSlaughterFilter, nullptr, 0 },
		{ "RA3CashBackPercent", INI::parseReal, nullptr, offsetof(RA3SlaughterContainModuleData, m_cashBackPercent) },
		{ "RA3SlaughterFX", INI::parseFXList, nullptr, offsetof(RA3SlaughterContainModuleData, m_slaughterFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SlaughterContain::RA3SlaughterContain( Thing *thing, const ModuleData *moduleData ) : RA3EngineerContain( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SlaughterContain::~RA3SlaughterContain()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3SlaughterContain::ra3On()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SLAUGHTER_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3SlaughterContain::isVictim( const Object *obj ) const
{
	const RA3SlaughterContainModuleData *d = getRA3SlaughterContainModuleData();
	return obj != nullptr && obj != getObject() && d->m_slaughterFilter.isSet() && ra3On() && d->m_slaughterFilter.matches(obj, getObject());
}

//-------------------------------------------------------------------------------------------------
/** One the filter takes: in whatever the building holds (STAND-IN: the building alive, not going up, not sold; the original's other
	* tests at the order E0); the rest: RA3EngineerContain's rules */
//-------------------------------------------------------------------------------------------------
Bool RA3SlaughterContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (isVictim(obj))
	{
		const Object *us = getObject();
		// OpenCNC (rules 4, E241 12-13, group 2 no. 15 SLAUGHTER_FROZEN: R50-61, 750090 E2 + t50a c-c E3) disabled by any type (the full freeze,
		// EMP, low power ...): not for a vehicle, so no enter order and one on its way gives up. (E260 12-14, the 51st round's: R51-21 =
		// R51B-77, 6E7F90 (the container's vt+0x94, asked by the enter state 716480, the collision 751460 and the take 750090) refuses a crane
		// with any disabled bit (6E7FAB-6E7FB4), E2, t51a c-c E3: the order side made final, E241-D1; E274 12-18, R52-66, E2: cursor asks
		// the same vt+0x94 isValidContainerFor -- promoted final).
		// GGC_RA3_SLAUGHTER_FROZEN_OLD=1: as before
		if (slaughterFrozenOn() && us->isDisabled())
			return FALSE;
		return !us->isEffectivelyDead() && !us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !us->testStatus(OBJECT_STATUS_SOLD);
	}
	return RA3EngineerContain::isValidContainerFor(obj, checkCapacity);
}

//-------------------------------------------------------------------------------------------------
Bool RA3SlaughterContain::ra3CanAlwaysEnter( const Object *obj ) const
{
	return isVictim(obj);
}

//-------------------------------------------------------------------------------------------------
/** 7D37F0: one the filter takes is not contained, it is slaughtered at once; the rest as RA3EngineerContain (OpenContain) takes them */
//-------------------------------------------------------------------------------------------------
void RA3SlaughterContain::addToContain( Object *obj )
{
	if (isVictim(obj) && !obj->isDestroyed())
	{
		// OpenCNC (rules 4, E241 12-13, group 2 no. 15 SLAUGHTER_FROZEN: R50-61; 750090's test of its container's +0x26C, E2) the crane disabled
		// by any type: nothing (the vehicle neither taken nor contained; one bumping into it or ending its move by it stays outside).
		// GGC_RA3_SLAUGHTER_FROZEN_OLD=1: taken, as before
		if (slaughterFrozenOn() && getObject()->isDisabled())
		{
			if (slaughterLog())
				fprintf(stderr, "[ra3slaughter] f=%u %s %u disabled: %s %u not taken\n", TheGameLogic->getFrame(),
					getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), obj->getTemplate()->getName().str(),
					(unsigned)obj->getID());
			return;
		}
		slaughter(obj);
		return;
	}
	RA3EngineerContain::addToContain(obj);
}

//-------------------------------------------------------------------------------------------------
/** 7D37F0 (E1; its eligibility slot 6D6530 always true, E2): without a player nothing. The price: the template's (7DF7E0(template, player,
	* 0, -1): BuildCost x 1), not its health. Price and CashBackPercent above 0: back = (float)ceil(price x percent); the player's money
	* there: times the building's PRODUCTION fold (4DAA10(13)) when it has one, ceil'ed, deposited (84CA30; STAND-IN: our deposit, its
	* sound, no income count); the building gains ceil(back) experience when it takes any (6FA360 -> 743920). Then (no squad member: none in
	* Red Alert 3) the SlaughterFX at the building's place, the kill (79EA50(UNRESISTABLE, SLAUGHTERED); DEATH_EXTRA_7 stands in) and
	* destroyObject (4EE150). Lua event 14, 86A860, the score book (84DF90) and the drawable's flag: not built */
// (E249 12-13, the third cycle's group 2 no. 20 L9: t50a c = r50_t50a_result_C R50TC-2, E3 + E2: the original's kill is death 18
// SLAUGHTERED (Death.xsd's order), the vehicle's death modules go off: E216-WRECK) as ours; DEATH_EXTRA_7 still stands in for it (no
// data names SLAUGHTERED)
//-------------------------------------------------------------------------------------------------
void RA3SlaughterContain::slaughter( Object *obj )
{
	const RA3SlaughterContainModuleData *d = getRA3SlaughterContainModuleData();
	Object *us = getObject();
	Player *owner = obj->getControllingPlayer();
	if (owner == nullptr)
		return;
	const Int price = obj->getTemplate()->friend_getBuildCost();
	Real back = 0.0f, fold = 1.0f;
	Int cash = 0, experience = 0;
	if (price > 0 && d->m_cashBackPercent > 0.0f)
	{
		back = (Real)(Int)ceilf((Real)price * d->m_cashBackPercent);
		if (Money *money = owner->getMoney())
		{
			const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(us);
			Real f = 1.0f;
			if (pool != nullptr && pool->fold(RA3AttributeModifierPool::PRODUCTION, f))
			{
				back = f * back;
				fold = f;
			}
			cash = (Int)ceilf(back);
			if (cash > 0)
			{
				money->deposit((UnsignedInt)cash, TRUE, FALSE);
				// OpenCNC (Soviet Playtest-20 S16: retail 0x007D37F0 -> 0x0086A630 "+$%d" floating callout over recycling Crane)
				if (TheInGameUI)
					TheInGameUI->addRA3CashFloatingText(us, cash, owner);
			}
		}
		experience = (Int)ceilf(back);
		ExperienceTracker *tracker = us->getExperienceTracker();
		if (experience > 0 && tracker != nullptr && tracker->isAcceptingExperiencePoints())
			tracker->addExperiencePoints(experience, TRUE);
		else
			experience = 0;
	}
	if (slaughterLog())
		fprintf(stderr, "[ra3slaughter] f=%u %s %u takes %s %u (player %d, health %.1f): price %d x %.9g, fold %.9g -> money %d, xp %d, fx %s\n",
			TheGameLogic->getFrame(), us->getTemplate()->getName().str(), (unsigned)us->getID(), obj->getTemplate()->getName().str(),
			(unsigned)obj->getID(), (int)owner->getPlayerIndex(), obj->getBodyModule() ? obj->getBodyModule()->getHealth() : 0.0f, price,
			d->m_cashBackPercent, fold, cash, experience, d->m_slaughterFX ? "yes" : "none");
	FXList::doFXPos(d->m_slaughterFX, us->getPosition());
	if (obj->getBodyModule() != nullptr)
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_EXTRA_7);
	TheGameLogic->destroyObject(obj);
}

//-------------------------------------------------------------------------------------------------
void RA3SlaughterContain::crc( Xfer *xfer )
{
	RA3EngineerContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (E216 12-08: nothing of its own) */
//-------------------------------------------------------------------------------------------------
void RA3SlaughterContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3EngineerContain::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SlaughterContain::loadPostProcess()
{
	RA3EngineerContain::loadPostProcess();
}
