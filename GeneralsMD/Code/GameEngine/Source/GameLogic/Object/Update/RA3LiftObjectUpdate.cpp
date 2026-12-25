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

// RA3LiftObjectUpdate.cpp -- Yuriko's psychic crush (RA3LiftObjectUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include "Common/LogicSwitch.h"


#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
const Real MAX_HEIGHT = 25.0f;   ///< (an air target above 30)

Real groundUnder(const Object *o)
{
	Real z = TheTerrainLogic->getGroundHeight(o->getPosition()->x, o->getPosition()->y);
	if (RA3Pathfinder::ra3LandingSurfaceKillOn())
	{
		Real waterZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(o->getPosition()->x, o->getPosition()->y, &waterZ) && waterZ > z)
			z = waterZ;
	}
	return z;
}

/// (2026-10-30, test5) as the original: up to MaxElevationFromGround while she holds it (the warrior she held from f3746
/// was about 45 up by f3770), marked LIFTED_INTO_AIR (an air target then, but one her crush still takes and her
/// AirborneKiller does not: ANTI_LIFTED_GROUND_UNIT); let go, it falls (the warrior: down in about 10 frames from there,
/// 225 units/s^2). GGC_RA3_LIFT_OLD=1: as before (25 up at most, lowered as fast as it rose)
bool liftOld()
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_LIFT_OLD") && GGC_LOGIC_ENV("GGC_RA3_LIFT_OLD")[0] == '1';
	return old;
}

bool liftAaFlailOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LIFT_AA_FLAIL_OLD");
	return liftOld() || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1');
}

/// OpenCNC (Empire Playtest-2 E4, IDA 0x007D6100 + JapanCommandoTech1.xml:577-591, 692-702 + Weapon.xml:372-441):
/// JapanCommandoTech1AirborneKiller targets any airborne unit (RequiredAntiMask="ANTI_AIRBORNE_VEHICLE ANTI_AIRBORNE_INFANTRY",
/// ForbiddenAntiMask="ANTI_LIFTED_GROUND_UNIT", SpecialObjectFilter="TRANSFORMER INFANTRY VEHICLE STRUCTURE"), NOT just KINDOF_AIRCRAFT
/// (zero Empire airborne units -- Rocket Angel, Jet Tengu, Chopper-VX, Sky-Wing, Burst Drone -- have KINDOF_AIRCRAFT).
bool ykAirborneKillOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_YURIKO_AIRBORNE_KILL_OLD");
	return !liftAaFlailOld() && !(v != nullptr && v[0] == '1');
}

Bool isAirborneCrashTarget(const Object *o)
{
	if (!o)
		return FALSE;
	if (ykAirborneKillOn())
		return o->isAirborneTarget() && !RA3WeaponStatuses::isOn(o, "LIFTED_INTO_AIR");
	return o->isKindOf(KINDOF_AIRCRAFT);
}

struct CrashingAirbornePair
{
	const RA3LiftObjectUpdate *lifter;
	ObjectID victimId;
};
std::vector<CrashingAirbornePair> s_crashingAirborne;

void setCrashingAirborneFor(const RA3LiftObjectUpdate *lifter, ObjectID victimId)
{
	for (size_t i = 0; i < s_crashingAirborne.size();)
	{
		if (s_crashingAirborne[i].lifter == lifter || (victimId != INVALID_ID && s_crashingAirborne[i].victimId == victimId))
			s_crashingAirborne.erase(s_crashingAirborne.begin() + i);
		else
			++i;
	}
	if (lifter != nullptr && victimId != INVALID_ID)
		s_crashingAirborne.push_back(CrashingAirbornePair{lifter, victimId});
}

void crashLiftedAircraft(Object *lifter, Object *victim, const WeaponTemplate *crashWeapon)
{
	if (!victim)
		return;
	const Coord3D crashPos = *victim->getPosition();
	if (!victim->isEffectivelyDead())
	{
		DamageInfo di;
		di.in.m_damageType = DAMAGE_UNRESISTABLE;
		di.in.m_deathType = DEATH_EXPLODED;
		di.in.m_sourceID = lifter ? lifter->getID() : INVALID_ID;
		di.in.m_amount = HUGE_DAMAGE_AMOUNT;
		victim->attemptDamage(&di);
	}
	if (crashWeapon)
		TheWeaponStore->createAndFireTempWeapon(crashWeapon, victim, &crashPos);
}

void updateImpendingDoom(Object *o)
{
	if (!o || liftAaFlailOld() || !o->isKindOf(KINDOF_INFANTRY))
		return;
	const BodyModuleInterface *body = o->getBodyModule();
	if (body && body->getMaxHealth() > 0.0f && body->getHealth() <= 0.1f * body->getMaxHealth())
		o->setModelConditionState(MODELCONDITION_IMPENDING_DOOM);
}

void setLifted(Object *o, Bool on)
{
	if (!o || liftOld())
		return;
	const bool aaFlail = !liftAaFlailOld();
	const Bool isAir = on ? isAirborneCrashTarget(o) : FALSE;
	if (!aaFlail || !isAir)
		RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", on);
	if (aaFlail && (!isAir || !on))
	{
		if (on)
		{
			o->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			updateImpendingDoom(o);
		}
		else
		{
			o->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			o->clearModelConditionState(MODELCONDITION_IMPENDING_DOOM);
		}
	}
}

/// (P2) the ballistic flight's way (claude/P2弹道运动规格.md §2): what it holds rises LiftVelocity a frame, held while its
/// holds last, thrown when let go; not with GGC_RA3_LIFT_OLD=1
RA3PhysicsBehavior *ballisticPhysics(Object *o)
{
	if (!o || liftOld() || !RA3PhysicsBehavior::ra3Ballistic(o))
		return nullptr;
	return RA3PhysicsBehavior::of(o);
}

Bool ballisticLog()
{
	static const Bool on = getenv("GGC_RA3_BALLISTICLOG") != nullptr && getenv("GGC_RA3_BALLISTICLOG")[0] == '1';
	return on;
}
} // namespace

void RA3LiftObjectUpdateModuleData::parseModelStateFilter(INI *ini, void *, void *store, const void *)
{
	const char *condTok = ini->getNextToken();
	if (!condTok)
		return;
	const Int bit = ModelConditionFlags::getSingleBitFromName(condTok);
	if (bit < 0)
		return;
	ModelStateEntry e;
	e.m_condition = (ModelConditionFlagType)bit;
	e.m_filter.parse(ini);
	static_cast<std::vector<ModelStateEntry> *>(store)->push_back(e);
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LiftObjectLinkID", INI::parseInt, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_linkId) },
		{ "LiftVelocity", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_liftVelocity) },
		{ "MaxElevation", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_maxElevation) },
		{ "MaxTimeLifted", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_maxTimeLifted) },
		{ "TimeIncrement", INI::parseDurationReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_timeIncrement) },
		{ "CrusherModifiesVelocity", INI::parseBool, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_crusherModifiesVelocity) },
		{ "MaxStructureShakeVelocity", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_maxStructureShakeVelocity) },
		{ "AirplaneCrashWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_airplaneCrashWeapon) },
		{ "SoftLandingWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_softLandingWeapon) },
		{ "ShakeIntensity", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_shakeIntensity) },
		{ "ShakeRadius", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_shakeRadius) },
		{ "ModelStateFilter", RA3LiftObjectUpdateModuleData::parseModelStateFilter, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_modelStates) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate::RA3LiftObjectUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_victim(INVALID_ID), m_until(0), m_started(0), m_lowering(INVALID_ID), m_fallSpeed(0), m_holdLeft(0), m_holds(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate::~RA3LiftObjectUpdate()
{
	setCrashingAirborneFor(this, INVALID_ID);
}

//-------------------------------------------------------------------------------------------------
Bool RA3LiftObjectUpdate::isCrashingAirborne(const Object *obj)
{
	if (!obj || s_crashingAirborne.empty() || !obj->isDisabledByType(DISABLED_HELD) || !ykAirborneKillOn())
		return FALSE;
	const ObjectID id = obj->getID();
	for (const CrashingAirbornePair &p : s_crashingAirborne)
		if (p.victimId == id)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate *RA3LiftObjectUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3LiftObjectUpdate");
	return obj ? static_cast<RA3LiftObjectUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate *RA3LiftObjectUpdate::ofLink(const Object *obj, Int linkId)
{
	if (!obj)
		return nullptr;
	// (Uprising 0x6E9D70: the first with that link; link 0: the first one)
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if (RA3LiftObjectUpdate *lu = dynamic_cast<RA3LiftObjectUpdate *>(*m))
			if (linkId == 0 || lu->getLinkId() == linkId)
				return lu;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::applyModelStateForVictim(const Object *victim, Bool on)
{
	if (!victim)
		return;
	Object *owner = getObject();
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	for (const RA3LiftObjectUpdateModuleData::ModelStateEntry &e : d->m_modelStates)
	{
		if (e.m_condition != MODELCONDITION_INVALID && (!e.m_filter.isSet() || e.m_filter.matches(victim, owner)))
		{
			if (on)
				owner->setModelConditionState(e.m_condition);
			else
				owner->clearModelConditionState(e.m_condition);
			break;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::addAreaLifted(Object *victim)
{
	if (!victim || victim->isEffectivelyDead())
		return;
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	if (isAirborneCrashTarget(victim) && victim->isAirborneTarget() && d->m_airplaneCrashWeapon)
	{
		if (liftAaFlailOld())
			TheWeaponStore->createAndFireTempWeapon(d->m_airplaneCrashWeapon, getObject(), victim);
		else
			crashLiftedAircraft(getObject(), victim, d->m_airplaneCrashWeapon);
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	// (0x7D5FC0: TimeIncrement for a new one; one held already that much more, MaxTimeLifted at most)
	const UnsignedInt more = (UnsignedInt)d->m_timeIncrement;
	const UnsignedInt until = now + more;
	for (AreaLiftedEntry &e : m_areaVictims)
	{
		if (e.id == victim->getID())
		{
			e.untilFrame = std::min(std::max(e.untilFrame, now) + more, now + d->m_maxTimeLifted);
			setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
			return;
		}
	}
	if (RA3PhysicsBehavior *physics = ballisticPhysics(victim))
		physics->ra3AbortFlight();
	victim->setDisabled(DISABLED_HELD);
	setLifted(victim, TRUE);
	if (AIUpdateInterface *ai = victim->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	applyModelStateForVictim(victim, TRUE);
	AreaLiftedEntry entry;
	entry.id = victim->getID();
	entry.untilFrame = until;
	m_areaVictims.push_back(entry);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// 0x7EF430: that one no longer held (FlingStoredObjectsSpecialPower); drop: let go as at the end of its time (0x7E4BE0)
Bool RA3LiftObjectUpdate::takeLifted(ObjectID id, Bool drop)
{
	for (size_t i = 0; i < m_areaVictims.size(); ++i)
		if (m_areaVictims[i].id == id)
		{
			Object *v = TheGameLogic->findObjectByID(id);
			if (v && drop)
				m_areaVictims[i].untilFrame = TheGameLogic->getFrame();
			else
			{
				if (v)
				{
					applyModelStateForVictim(v, FALSE);
					v->clearDisabled(DISABLED_HELD);
					setLifted(v, FALSE);
				}
				m_areaVictims.erase(m_areaVictims.begin() + i);
			}
			return TRUE;
		}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** 7CD840: which of its three attacks the holder shows, by what it takes hold of: REACT_3 for a structure, REACT_1 for
	infantry, REACT_2 for the rest, none for one that crashes. They stay till the next one is taken */
//-------------------------------------------------------------------------------------------------
static void showHoldOf(Object *holder, const Object *victim, Bool crashes)
{
	if (!RA3WeaponStatuses::setsReactionStates())
		return;
	ModelConditionFlags clear, set;
	clear.set(MODELCONDITION_REACT_1);
	clear.set(MODELCONDITION_REACT_2);
	clear.set(MODELCONDITION_REACT_3);
	if (!crashes)
		set.set(victim->isKindOf(KINDOF_STRUCTURE) ? MODELCONDITION_REACT_3 :
			victim->isKindOf(KINDOF_INFANTRY) ? MODELCONDITION_REACT_1 : MODELCONDITION_REACT_2);
	holder->clearAndSetModelConditionFlags(clear, set);
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::lift( Object *victim, UnsignedInt lifetime )
{
	if (victim && !victim->isEffectivelyDead() && m_victim != victim->getID())
		showHoldOf(getObject(), victim, isAirborneCrashTarget(victim));
	const Bool isCrash = !liftAaFlailOld() && isAirborneCrashTarget(victim);
	const Bool allowAirborne = !liftAaFlailOld() &&
		victim != nullptr && (isCrash || RA3WeaponStatuses::isOn(victim, "LIFTED_INTO_AIR"));
	if (!victim || victim->isEffectivelyDead() || victim->isKindOf(KINDOF_STRUCTURE) ||
	    (!allowAirborne && victim->isAirborneTarget()))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_victim != victim->getID())
	{
		setCrashingAirborneFor(this, INVALID_ID);
		m_victimIsAirborneCrash = FALSE;
		if (Object *old = TheGameLogic->findObjectByID(m_victim))
			letGo(old);
		m_victim = victim->getID();
		m_victimIsAirborneCrash = isCrash;
		if (isCrash && ykAirborneKillOn())
			setCrashingAirborneFor(this, m_victim);
		m_started = now;
		m_holdLeft = 0.0f;
		m_holds = 0;
		// (P2) one in flight (thrown, coming down) is taken out of it where it is (7BA340 (0, 1))
		if (RA3PhysicsBehavior *physics = ballisticPhysics(victim))
			physics->ra3AbortFlight();
		if (isCrash && ykAirborneKillOn())
		{
			if (PhysicsBehavior *phys = victim->getPhysics())
			{
				phys->scrubVelocity2D(0.0f);
				phys->scrubVelocityZ(0.0f);
			}
		}
		victim->setDisabled(DISABLED_HELD);
		setLifted(victim, TRUE);
		applyModelStateForVictim(victim, TRUE);
		if (AIUpdateInterface *ai = victim->getAI())
		{
			if (isCrash && ykAirborneKillOn())
				RA3AIUpdateInterface::fromAI(ai)->ra3WakeNow();
			else
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
		}
	}
	m_until = now + lifetime;
	// (P2) each hold adds TimeIncrement, MaxTimeLifted at most: whole frames (7D6100's counter is an integer; 0.5 s at 15
	// frames a second makes 7, as the original's other times: truncated)
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	m_holdLeft += (Real)(Int)d->m_timeIncrement;
	if (m_holdLeft > (Real)d->m_maxTimeLifted)
		m_holdLeft = (Real)d->m_maxTimeLifted;
	++m_holds;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** Let go: it comes down (lowering) */
//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::letGo( Object *victim )
{
	setCrashingAirborneFor(this, INVALID_ID);
	m_victimIsAirborneCrash = FALSE;
	m_victim = INVALID_ID;
	if (!victim)
		return;
	applyModelStateForVictim(victim, FALSE);
	if (const WeaponTemplate *softWpn = getRA3LiftObjectUpdateModuleData()->m_softLandingWeapon)
		if (!victim->isEffectivelyDead())
			TheWeaponStore->createAndFireTempWeapon(softWpn, getObject(), victim);
	// (P2) thrown with no velocity by its holder (771420 (0, holder, -, random heading)): straight down to the ground,
	// turning to a random heading; held till it lands
	if (RA3PhysicsBehavior *physics = ballisticPhysics(victim))
	{
		if (ballisticLog())
			fprintf(stderr, "[ra3ballistic] frame %u %u let go by %u after %u holds (held since frame %u)\n", TheGameLogic->getFrame(),
				(unsigned)victim->getID(), (unsigned)getObject()->getID(), m_holds, m_started);
		physics->ra3SetReleaseHeldOnLand();
		Coord3D none;
		none.zero();
		physics->ra3LaunchWithVelocity(none, getObject(), nullptr, TRUE);
		if (physics->ra3InFlight())
			return;
		victim->clearDisabled(DISABLED_HELD);
		setLifted(victim, FALSE);
		return;
	}
	// (the one still coming down from before: on the ground now)
	if (Object *before = TheGameLogic->findObjectByID(m_lowering))
	{
		Coord3D pos = *before->getPosition();
		pos.z = groundUnder(before);
		before->setPosition(&pos);
		before->clearDisabled(DISABLED_HELD);
		setLifted(before, FALSE);
	}
	m_lowering = victim->getID();
	m_fallSpeed = 0;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LiftObjectUpdate::update()
{
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (P2) LiftVelocity a logic frame (the original's; half of it when ours ran at 30 frames a second)
	const Bool ballistic = ballisticPhysics(TheGameLogic->findObjectByID(m_victim)) != nullptr;
	const Real step = ballistic ? d->m_liftVelocity : d->m_liftVelocity * 0.5f;
	const Real top = liftOld() ? (d->m_maxElevation < MAX_HEIGHT ? d->m_maxElevation : MAX_HEIGHT) : d->m_maxElevation;
	// coming down, held till it is on the ground
	if (Object *down = TheGameLogic->findObjectByID(m_lowering))
	{
		Coord3D pos = *down->getPosition();
		const Real ground = groundUnder(down);
		Real drop = step;
		if (!liftOld())
		{
			const Real fps = (Real)LOGICFRAMES_PER_SECOND;
			m_fallSpeed += 225.0f / (fps * fps);
			drop = m_fallSpeed;
		}
		pos.z = pos.z - drop > ground ? pos.z - drop : ground;
		down->setPosition(&pos);
		if (pos.z <= ground)
		{
			down->clearDisabled(DISABLED_HELD);
			setLifted(down, FALSE);
			m_lowering = INVALID_ID;
			m_fallSpeed = 0;
		}
	}
	else
		m_lowering = INVALID_ID;
	Object *victim = TheGameLogic->findObjectByID(m_victim);
	const Bool isAircraftCrash = victim != nullptr && !liftAaFlailOld() &&
		(ykAirborneKillOn() ? m_victimIsAirborneCrash : victim->isKindOf(KINDOF_AIRCRAFT));
	// (P2) held while its holds last (the original's counter), not while she shoots
	const Bool over = isAircraftCrash ? FALSE : (ballistic ? m_holdLeft <= 0.0f : (now > m_until || now > m_started + d->m_maxTimeLifted));
	if (victim && (victim->isEffectivelyDead() || obj->isEffectivelyDead() || over))
	{
		if (victim->isEffectivelyDead() || (isAircraftCrash && ykAirborneKillOn() && obj->isEffectivelyDead()))
		{
			applyModelStateForVictim(victim, FALSE);
			victim->clearDisabled(DISABLED_HELD);
			setLifted(victim, FALSE);
			setCrashingAirborneFor(this, INVALID_ID);
			m_victimIsAirborneCrash = FALSE;
			m_victim = INVALID_ID;
		}
		else
			letGo(victim);
		victim = nullptr;
	}
	if (victim)
	{
		updateImpendingDoom(victim);
		Coord3D pos = *victim->getPosition();
		const Real ground = groundUnder(victim);
		if (isAircraftCrash)
		{
			if (ykAirborneKillOn())
			{
				if (PhysicsBehavior *phys = victim->getPhysics())
				{
					phys->scrubVelocity2D(0.0f);
					phys->scrubVelocityZ(0.0f);
				}
			}
			const Real crashStep = 15.0f > step ? 15.0f : step;
			pos.z = pos.z - crashStep > ground ? pos.z - crashStep : ground;
			victim->setPosition(&pos);
			if (pos.z <= ground + 0.5f)
			{
				applyModelStateForVictim(victim, FALSE);
				victim->clearDisabled(DISABLED_HELD);
				setLifted(victim, FALSE);
				setCrashingAirborneFor(this, INVALID_ID);
				m_victimIsAirborneCrash = FALSE;
				m_victim = INVALID_ID;
				crashLiftedAircraft(obj, victim, d->m_airplaneCrashWeapon);
			}
		}
		else if (ballistic)
		{
			// (7D6100: below the top, up LiftVelocity; one hold frame less)
			if (top > pos.z - ground)
			{
				pos.z += step;
				victim->setPosition(&pos);
			}
			m_holdLeft -= 1.0f;
		}
		else if (pos.z < ground + top)
		{
			pos.z = pos.z + step < ground + top ? pos.z + step : ground + top;
			victim->setPosition(&pos);
		}
	}
	else
	{
		setCrashingAirborneFor(this, INVALID_ID);
		m_victimIsAirborneCrash = FALSE;
		m_victim = INVALID_ID;
	}

	for (size_t i = 0; i < m_areaVictims.size();)
	{
		Object *av = TheGameLogic->findObjectByID(m_areaVictims[i].id);
		if (!av || av->isEffectivelyDead() || obj->isEffectivelyDead() || now >= m_areaVictims[i].untilFrame)
		{
			if (av)
			{
				applyModelStateForVictim(av, FALSE);
				if (av->isEffectivelyDead())
				{
					av->clearDisabled(DISABLED_HELD);
					setLifted(av, FALSE);
				}
				else
				{
					if (const WeaponTemplate *softWpn = d->m_softLandingWeapon)
						TheWeaponStore->createAndFireTempWeapon(softWpn, obj, av);
					if (RA3PhysicsBehavior *phys = ballisticPhysics(av))
					{
						phys->ra3SetReleaseHeldOnLand();
						Coord3D none;
						none.zero();
						phys->ra3LaunchWithVelocity(none, obj, nullptr, TRUE);
						if (!phys->ra3InFlight())	// (771420: an aircraft alive is not thrown; letGo looks as well)
						{
							av->clearDisabled(DISABLED_HELD);
							setLifted(av, FALSE);
						}
					}
					else
					{
						Coord3D p = *av->getPosition();
						p.z = groundUnder(av);
						av->setPosition(&p);
						av->clearDisabled(DISABLED_HELD);
						setLifted(av, FALSE);
						if (TheAI && !av->isEffectivelyDead())
							RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(av, obj->getID(), TRUE);
					}
				}
			}
			m_areaVictims.erase(m_areaVictims.begin() + i);
		}
		else
		{
			Coord3D pos = *av->getPosition();
			const Real ground = groundUnder(av);
			if (pos.z < ground + top)
			{
				// (0x7D6100: below the top, up LiftVelocity a frame)
				pos.z += d->m_liftVelocity;
				av->setPosition(&pos);
			}
			++i;
		}
	}
	return (m_victim == INVALID_ID && m_lowering == INVALID_ID && m_areaVictims.empty()) ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::onDelete()
{
	const Bool wasCrash = m_victimIsAirborneCrash;
	setCrashingAirborneFor(this, INVALID_ID);
	m_victimIsAirborneCrash = FALSE;
	// (P2) the one it holds is let go (thrown down)
	if (Object *held = TheGameLogic->findObjectByID(m_victim))
	{
		if (wasCrash && ykAirborneKillOn())
		{
			applyModelStateForVictim(held, FALSE);
			held->clearDisabled(DISABLED_HELD);
			setLifted(held, FALSE);
			m_victim = INVALID_ID;
		}
		else if (ballisticPhysics(held) && !held->isEffectivelyDead())
		{
			letGo(held);
			m_victim = INVALID_ID;
		}
	}
	for (ObjectID id : { m_victim, m_lowering })
		if (Object *o = TheGameLogic->findObjectByID(id))
		{
			Coord3D pos = *o->getPosition();
			pos.z = groundUnder(o);
			o->setPosition(&pos);
			o->clearDisabled(DISABLED_HELD);
			setLifted(o, FALSE);
			if (TheAI && !o->isEffectivelyDead())
				RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(o, getObject()->getID(), TRUE);
		}
	for (const AreaLiftedEntry &e : m_areaVictims)
		if (Object *o = TheGameLogic->findObjectByID(e.id))
		{
			applyModelStateForVictim(o, FALSE);
			Coord3D pos = *o->getPosition();
			pos.z = groundUnder(o);
			o->setPosition(&pos);
			o->clearDisabled(DISABLED_HELD);
			setLifted(o, FALSE);
			if (TheAI && !o->isEffectivelyDead())
				RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(o, getObject()->getID(), TRUE);
		}
	m_areaVictims.clear();
	m_victim = m_lowering = INVALID_ID;
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_victim );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the one it holds, till when, since when, the one coming down
	* 2: (2026-10-30) how fast that one falls
	* 3: (P2) how long it is held still, the holds */
//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_victim );
	xfer->xferUnsignedInt( &m_until );
	xfer->xferUnsignedInt( &m_started );
	xfer->xferObjectID( &m_lowering );
	if (version >= 2)
		xfer->xferReal( &m_fallSpeed );
	if (version >= 3)
	{
		xfer->xferReal( &m_holdLeft );
		xfer->xferUnsignedInt( &m_holds );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
