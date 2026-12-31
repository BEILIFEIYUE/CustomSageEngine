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


// RA3ShieldSphereUpdate.cpp -- the Athena cannon's shield (RA3ShieldSphereUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"


#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "Common/GlobalData.h"	// CustomSageEngine (rules 4, E178 12-06) the shields and black hole armors package
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"

#include <algorithm>
#include <cmath>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include "Common/SageGame.h"

namespace
{
/// the objects whose shield is up, in the order they went up
std::vector<ObjectID> s_up;
/// CustomSageEngine (rules 4, E178 12-06, BOMB-9: 776A20's table at TheShieldSphereManager +0x670, up to 400) the projectiles weapons launched
std::vector<ObjectID> s_shots;

/// (E178, BOMB-9: 6F5930, E1) a step p0 -> p1 against a sphere (middle c, radius r): where it meets it. A step (squared) under 0.0001: p0
/// when p1 is inside; else the far root t1 = (s - b) / 2a in (0.0001, 1]: the near one t2 when it is in [0.0001, t1], else t1 (a step
/// from inside out of it: where it leaves); t1 not: t2 in (0.0001, 1]. The original's order of the float steps
Bool ra3SegmentSphere(const Coord3D &c, Real r, const Coord3D &p0, const Coord3D &p1, Coord3D &out)
{
	const Real fx = p0.x - c.x, fy = p0.y - c.y, fz = p0.z - c.z;
	const Real dx = p1.x - p0.x, dy = p1.y - p0.y, dz = p1.z - p0.z;
	const Real a = (dz * dz + dy * dy) + dx * dx;
	if (a < 0.0001f)
	{
		const Real qx = p1.x - c.x, qy = p1.y - c.y, qz = p1.z - c.z;
		if ((qz * qz + qy * qy) + qx * qx <= r * r)
		{
			out = p0;
			return TRUE;
		}
		return FALSE;
	}
	const Real b = ((dz * fz + dx * fx) + dy * fy) * 2.0f;
	const Real disc = b * b - ((((fz * fz + fx * fx) + fy * fy) - r * r) * a) * 4.0f;
	if (disc < 0.0f)
		return FALSE;
	const Real s = sqrtf(disc);
	const Real inv = 1.0f / (a * 2.0f);
	const Real t1 = (s - b) * inv;
	Real t;
	if (t1 > 0.0001f && t1 <= 1.0f)
	{
		const Real t2 = (-0.0f - b - s) * inv;
		t = (t2 > t1 || t2 < 0.0001f) ? t1 : t2;
	}
	else
	{
		t = (-0.0f - b - s) * inv;
		if (!(t > 0.0001f && t <= 1.0f))
			return FALSE;
	}
	out.x = p0.x + dx * t;
	out.y = p0.y + dy * t;
	out.z = dz * t + p0.z;
	return TRUE;
}

/// CustomSageEngine (rules 4, E235 12-12, the third cycle's P2 SHIELD_IMMOBILE: R50-52 / R50C-6) rules 4 and CSE_RA3_SHIELD_IMMOBILE_OLD not 1
Bool ra3ShieldImmobileOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHIELD_IMMOBILE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// CSE_RA3_EFFECTS=2: the shields' catches (reads only)
Bool ra3LogShield()
{
	static const Bool on = getenv("CSE_RA3_EFFECTS") && getenv("CSE_RA3_EFFECTS")[0] == '2';
	return on;
}

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<RA3ObjectFilter *>(store)->parse(ini);
}

/// CSE_RA3_SHIELD_START_OLD=1: one that is up is not put up again; the unit's attack is ended as its shield goes up; TEMPORARILY_BUSY does not end it
Bool startsAsOriginal()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SHIELD_START_OLD"));
}

RA3ShieldSphereUpdate *findActiveShieldOn(Object *owner)
{
	if (!owner)
		return nullptr;
	for (BehaviorModule **m = owner->getBehaviorModules(); m && *m; ++m)
		if (RA3ShieldSphereUpdate *s = dynamic_cast<RA3ShieldSphereUpdate *>(*m))
			if (s->isActive())
				return s;
	return nullptr;
}

Real distance2D(const Object *a, const Object *b)
{
	const Real dx = a->getPosition()->x - b->getPosition()->x, dy = a->getPosition()->y - b->getPosition()->y;
	return sqrtf(dx * dx + dy * dy);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_specialPowerTemplate) },
		{ "RadiusMin", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_radiusMin) },
		{ "RadiusMax", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_radiusMax) },
		{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_duration) },
		{ "MaxDamage", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_maxDamage) },
		{ "NotAbsorbed", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_notAbsorbed) },
		{ "Status", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_status) },
		{ "ModelCondition", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_modelConditions) },
		{ "ShieldBone", INI::parseAsciiString, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_shieldBone) },
		{ "ShieldSize", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_shieldSize) },
		{ "AlliesPass", INI::parseBool, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_alliesPass) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_filter) },
		{ "InsideFilter", parseFilter, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_insideFilter) },
		// CustomSageEngine (rules 4, E178 12-06: the importer's ra3ShieldSphereLines)
		{ "RA3DurationSeconds", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_ra3DurationSeconds) },
		{ "RA3ScanFrequency", INI::parseReal, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_ra3ScanFrequency) },
		{ "RA3PositionOffset", INI::parseCoord3D, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_ra3Offset) },
		{ "RA3InitiallyActive", INI::parseBool, nullptr, offsetof(RA3ShieldSphereUpdateModuleData, m_ra3InitiallyActive) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ShieldSphereUpdate::RA3ShieldSphereUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ), m_started(0), m_until(0), m_absorbed(0.0f)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3ShieldSphereUpdate::~RA3ShieldSphereUpdate()
{
}

//-------------------------------------------------------------------------------------------------
const RA3ShieldSphereUpdate *RA3ShieldSphereUpdate::of(const Object *obj)
{
	if (!obj)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if (const RA3ShieldSphereUpdate *s = dynamic_cast<const RA3ShieldSphereUpdate *>(*m))
			return s;
	return nullptr;
}

Real RA3ShieldSphereUpdate::getRadius() const
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	if (m_until == 0)
		return 0.0f;
	// CustomSageEngine (rules 4, E178 12-06, R44C-7: 78A160 / 772C40 / 7731D0, E2 + E1) by what it has taken (MaxDamage / (Duration x 15) each frame
	// and the damage it took): (Max - taken) / Max x max(RadiusMax - RadiusMin, 1) + RadiusMin; CSE_RA3_SHIELD_ABSORB_OLD=1: as before
	if (ra3AbsorbOn())
		return (ra3Max() - m_absorbed) / ra3Max() * std::max(d->m_radiusMax - d->m_radiusMin, 1.0f) + d->m_radiusMin;
	// (V4, step 4) RadiusMax when it goes up, shrinking to RadiusMin over its Duration: the original's test2 (f8058 up:
	// the dome at its largest at once, at f8200, 9.4 s of 20, about 0.62 of it; the satellite beam with it, thick to
	// thin). Before: RadiusMin to RadiusMax in the first second, then the largest
	const Real span = (Real)(m_until > m_started ? m_until - m_started : 1);
	const Real gone = std::min((Real)(TheGameLogic->getFrame() - m_started) / span, 1.0f);
	return d->m_radiusMax - (d->m_radiusMax - d->m_radiusMin) * gone;
}

//-------------------------------------------------------------------------------------------------
Real RA3ShieldSphereUpdate::getDrawnSize() const
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	const Real radius = getRadius();
	return radius > 0.0f && d->m_radiusMax > 0.0f ? d->m_shieldSize * radius / d->m_radiusMax : 0.0f;
}

Bool RA3ShieldSphereUpdate::activeShieldRatioOf(const Object *obj, Real &outRatio)
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SHIELD_BAR_OLD");
	if (!obj || obj->isEffectivelyDead() || !TheGlobalData || !TheGlobalData->m_ra3Only ||
	    !RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1'))
		return FALSE;
	const RA3ShieldSphereUpdate *s = findActiveShieldOn(const_cast<Object *>(obj));
	if (!s || !s->isActive())
		return FALSE;
	const Real maxDmg = ra3AbsorbOn() ? s->ra3Max() : s->getRA3ShieldSphereUpdateModuleData()->m_maxDamage;
	if (maxDmg <= 0.0f || s->m_absorbed >= maxDmg)
		return FALSE;
	outRatio = std::max(0.0f, std::min(1.0f, (maxDmg - s->m_absorbed) / maxDmg));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Its statuses on or off: Red Alert 3's (RA3WeaponStatuses), and the engine's of that name; (R10.18, the user's issue 24)
	* its ModelCondition with them (the Athena's animation state for it shows its dome, ATHENASHIELD) */
//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::setStatus(Bool on)
{
	Object *obj = getObject();
	for (const AsciiString &st : getRA3ShieldSphereUpdateModuleData()->m_status)
	{
		RA3WeaponStatuses::setByData(obj, st.str(), on);
	}
	for (const AsciiString &mc : getRA3ShieldSphereUpdateModuleData()->m_modelConditions)
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName(mc.str());
		if (bit < 0)
			continue;
		if (on)
			obj->setModelConditionState((ModelConditionFlagType)bit);
		else
			obj->clearModelConditionState((ModelConditionFlagType)bit);
	}
	// CustomSageEngine (rules 4, E235 12-12, the third cycle's P2 SHIELD_IMMOBILE: R50-52 / R50C-6; 78A050 / 73ED50, E2: 78A0B5 `or [obj+84h],
	// 80000h`, 73ED87 `and [obj+84h], 0FFF7FFFFh`, the analysis session's check) up: Red Alert 3's status 51 IMMOBILE on, written in
	// whatever the data's Status lists; down (its end, taken down, deleted): off, whoever else set it (73ED87 clears the bit as it is).
	// Our move gates read it (RA3FsmTable ra3Immobile: 86's enter fails, its update holds the move: 8136B0 / 813800; AIStates
	// ra3MoveBlocked: 817C90 / 8084B0; AIUpdate doLocomotor: no step while it is on, 7DCFD0, E255 MOVER_IMMOBILE; CommandXlat
	// ra3SelectionDugIn's cursor: test10's status 52 taken for 51 too, E0). (E255 12-13, the fourth cycle's no. 5: R51-86, R51C-86-1 /
	// -2, r51_result_C-cont2, E2: 727370's jump table has a branch for the messages 2 / 90 / 122 / 190 only, and the command gate 717410
	// reads KindOf 4, not status 51; R47B-10's "717410 drops it for IMMOBILE" was the KindOf) the message 51 not sent: the original's goes
	// to nothing, so ours is the same: settled. A move under way: held from the next frame, on after it
	// is down (R51C-86-4: doLocomotor's gate). CSE_RA3_SHIELD_IMMOBILE_OLD=1 (and rules 2 / 3): none, as before
	if (isYurikoReflectShield())
	{
		if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RAU_SHIELD_REFLECT_OLD")))
			RA3WeaponStatuses::set(obj, "REFLECTING", on);	// (Uprising 0x7B17C0 / 0x76F830, E2: status 0xE1 = 225 REFLECTING)
	}
	else if (ra3ShieldImmobileOn())
		RA3WeaponStatuses::set(obj, "IMMOBILE", on);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::down()
{
	if (m_until == 0)
		return;
	m_until = 0;
	setStatus(FALSE);
	const ObjectID id = getObject()->getID();
	// CustomSageEngine (rules 4, E178 12-06, R44C-7 / BOMB-9: 73ED50 -> 70FDC0, its place in table A taken by the last; 73E9F0 lets go of the
	// ones it protects, E1)
	if (ra3SweepOn() || ra3AbsorbOn())
	{
		std::vector<ObjectID>::iterator it = std::find(s_up.begin(), s_up.end(), id);
		if (it != s_up.end())
		{
			*it = s_up.back();
			s_up.pop_back();
		}
		if (ra3AbsorbOn())
			ra3DropProtected();
		return;
	}
	s_up.erase(std::remove(s_up.begin(), s_up.end(), id), s_up.end());
}

//-------------------------------------------------------------------------------------------------
/** (Uprising 0x754C40, E2) with InitiallyActive it is up as its owner is made, no power asked: YurikoShieldProp's, which her maps' scripts put
	* there for its ten seconds. Called from RA3ObjectExtension::initDone once the object has its ID, statuses and partition entry.
	* CSE_RAU_SHIELD_BORN_OLD=1: it never goes up */
void RA3ShieldSphereUpdate::applyOnBirth(Object *obj)
{
	if (!obj || !Sage::isUprisingData() || !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RAU_SHIELD_BORN_OLD")))
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if (RA3ShieldSphereUpdate *s = dynamic_cast<RA3ShieldSphereUpdate *>(*m))
			if (s->getRA3ShieldSphereUpdateModuleData()->m_ra3InitiallyActive && s->m_until == 0)
				s->up();
}

//-------------------------------------------------------------------------------------------------
/** Its special power (the ActivateModuleSpecialPower's): up for Duration */
//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || obj->isEffectivelyDead())
		return FALSE;
	const Bool asOriginal = startsAsOriginal();
	if (m_until != 0)
	{
		if (!asOriginal)
			return FALSE;
		down();		// (78A050, E1: down first, then up anew; its power is ready a frame before it ends)
	}
	up();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::up()
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	Object *obj = getObject();
	const Bool asOriginal = startsAsOriginal();
	m_started = TheGameLogic->getFrame();
	m_until = m_started + std::max<UnsignedInt>(d->m_duration, 1);
	m_absorbed = 0.0f;
	setStatus(TRUE);
	// (V3 of the comparison with the original) the shield's order replaces what the Athena was doing: an attack stops (the
	// original's test2: one beam at the ground, none once the shield was up; ours fired 7 more, one every 110 frames).
	// CSE_RA3_SHIELDFIRE=1: as before
	// (78A050, 76B600; E1) not so: nothing there tells its AI anything (IdleWhenStartingPower is false in its data). It holds its fire because its weapon
	// has ForbiddenObjectStatus GENERIC_TOGGLE_STATE, which the shield sets, and goes on with its order after it
	const Bool shieldFire = asOriginal || (CSE_LOGIC_ENV("CSE_RA3_SHIELDFIRE") && CSE_LOGIC_ENV("CSE_RA3_SHIELDFIRE")[0] == '1');
	if (AIUpdateInterface *ai = obj->getAI())
		if (!shieldFire && ai->isAttacking())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	s_up.push_back(obj->getID());
	setWakeFrame(obj, UPDATE_SLEEP(m_until - m_started));
	// CustomSageEngine (rules 4, E178 12-06, R44C-7: 78A220 -> 78A050, E1 + E2) up till what it has taken reaches MaxDamage (78A160 each frame from
	// the next); its scan's count 0 and the ones it protects scanned at once (7731D0). CSE_RA3_SHIELD_ABSORB_OLD=1: Duration, as before
	if (ra3AbsorbOn())
	{
		m_until = m_started + 0x3FFFFFFF;
		m_ra3ScanCount = 0;
		ra3Scan();
		setWakeFrame(obj, UPDATE_SLEEP(1));
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ShieldSphereUpdate::update()
{
	// CustomSageEngine (rules 4, E178 12-06, R44C-7: 78A160, the machine code, E2) each frame while up: an owner with any disabled bit (+0x26C) has
	// taken MaxDamage; else what it has taken + MaxDamage / (Duration x 15) (float); at MaxDamage it is down; every trunc(ScanFrequency
	// x 15) frames the ones it protects scanned again (7731D0). Not hit, its radius still shrinks with the frames (this, not the damage
	// alone). CSE_RA3_SHIELD_ABSORB_OLD=1: down at Duration, as before
	if (ra3AbsorbOn() && m_until != 0)
	{
		Object *obj = getObject();
		const Real top = ra3Max();
		if (obj->isEffectivelyDead())
		{
			down();
			return UPDATE_SLEEP_FOREVER;
		}
		// (each of the 12 types; TEMPORARILY_BUSY is its AI's freeze)
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
		if (obj->isDisabled() || (ai != nullptr && ai->ra3FrozenNow() && startsAsOriginal()))
			m_absorbed = top;
		else
			m_absorbed = ra3Rate() + m_absorbed;
		if (m_absorbed >= top)
		{
			down();
			return UPDATE_SLEEP_FOREVER;
		}
		if (++m_ra3ScanCount >= ra3ScanFrames())
		{
			m_ra3ScanCount = 0;
			ra3Scan();
		}
		return UPDATE_SLEEP_NONE;
	}
	if (m_until == 0)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (getObject()->isEffectivelyDead() || now >= m_until)
	{
		down();
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(m_until - now);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::onDelete()
{
	down();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
/** Whether this shield takes that damage: the victim inside it and one Filter takes; the source outside (or one
	* InsideFilter takes); not a damage type it lets through, nor (AlliesPass) an ally's shot */
//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::takes(const Object *victim, const DamageInfo *damage) const
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	const Object *obj = getObject();
	if (m_until == 0 || obj->isEffectivelyDead())
		return FALSE;
	const Real radius = getRadius();
	if (distance2D(victim, obj) > radius)
		return FALSE;
	if (d->m_filter.isSet() && !d->m_filter.matches(victim, obj))
		return FALSE;
	const DamageType type = damage->in.m_damageType;
	if (type >= 0 && type < DAMAGE_NUM_TYPES)
	{
		const char *name = DamageTypeFlags::getBitNames()[type];
		for (const AsciiString &n : d->m_notAbsorbed)
			if (name && n.compareNoCase(name) == 0)
				return FALSE;
	}
	const Object *source = TheGameLogic->findObjectByID(damage->in.m_sourceID);
	if (!source || source == victim)
		return FALSE;
	if (d->m_alliesPass && obj->getRelationship(source) == ALLIES)
		return FALSE;
	if (distance2D(source, obj) <= radius && !(d->m_insideFilter.isSet() && d->m_insideFilter.matches(source, obj)))
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::absorbs(const Object *victim, const DamageInfo *damage)
{
	// CustomSageEngine (rules 4, E178 12-06, R44C-7) the protector list's turn instead (ra3Protect, from Object::attemptDamage)
	if (ra3AbsorbOn())
		return FALSE;
	if (s_up.empty() || !victim || !damage || damage->in.m_damageType == DAMAGE_UNRESISTABLE || damage->in.m_amount <= 0.0f)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3ShieldSphereUpdate");
	for (size_t i = 0; i < s_up.size(); ++i)
	{
		Object *owner = TheGameLogic->findObjectByID(s_up[i]);
		RA3ShieldSphereUpdate *shield = findActiveShieldOn(owner);
		if (!shield || !shield->takes(victim, damage))
			continue;
		const Real incomingAmt = damage->in.m_amount;
		shield->m_absorbed += incomingAmt;
		if (shield->isYurikoReflectShield())
			if (Object *src = TheGameLogic->findObjectByID(damage->in.m_sourceID))
				shield->onShieldAbsorbedDamage(src, *damage);
		const Real maxDamage = shield->getRA3ShieldSphereUpdateModuleData()->m_maxDamage;
		if (maxDamage > 0.0f && shield->m_absorbed >= maxDamage)
			shield->down();
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::rauSurfaceHit(const Coord3D &from, const Coord3D &to, Coord3D &hit) const
{
	return ra3SegmentSphere(ra3Middle(), getRadius(), from, to, hit);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::ra3EndsOnShield(const Object *target, const Coord3D &from, const Coord3D &to, Coord3D &hit)
{
	// (6DD5C0 -> 6E6B40, E1) its first protector; a black hole armor is in no table of spheres
	const std::vector<ObjectID> *protectors = RA3WeaponStatuses::protectors(target);
	if (protectors == nullptr || protectors->empty())
		return FALSE;
	const RA3ShieldSphereUpdate *shield = findActiveShieldOn(TheGameLogic->findObjectByID((*protectors)[0]));
	return shield != nullptr && ra3SegmentSphere(shield->ra3Middle(), shield->getRadius(), from, to, hit);
}

//-------------------------------------------------------------------------------------------------
/** CSE_RA3_SHIELD_SWEEP_OLD=1 only: the falling bombs' own test (RA3ProjectileUpdateOld.inl). The original has one sweep for every shot, a falling bomb's
	* too (773080, 772EB0, 772C40; ra3SweepShots): the sphere's middle is its owner's place + PositionOffset, its radius goes down with what the shield has taken
	* (getRadius), and one that starts inside is not caught (6F5930; E3: R50TB-21, R51TA-10) */
//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::ra3SweepHit(const Object *projectile, const Coord3D &from, const Coord3D &to, Coord3D &hit)
{
	if (ra3SweepOn())
		return FALSE;
	if (s_up.empty() || !projectile)
		return FALSE;
	const Real dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
	// (772C40) no test of a step under 0.0001 in each of x, y, z
	if (fabsf(dx) <= 0.0001f && fabsf(dy) <= 0.0001f && fabsf(dz) <= 0.0001f)
		return FALSE;
	const Real a = dx * dx + dy * dy + dz * dz;
	static const NameKeyType key = NAMEKEY("RA3ShieldSphereUpdate");
	Bool found = FALSE;
	for (size_t i = 0; i < s_up.size(); ++i)
	{
		Object *owner = TheGameLogic->findObjectByID(s_up[i]);
		RA3ShieldSphereUpdate *shield = findActiveShieldOn(owner);
		if (!shield || owner->isEffectivelyDead())
			continue;
		const Real r = shield->getRadius();
		if (r <= 0.0f)
			continue;
		if (shield->getRA3ShieldSphereUpdateModuleData()->m_alliesPass && owner->getRelationship(projectile) == ALLIES)
			continue;
		const Coord3D *c = owner->getPosition();
		const Real fx = from.x - c->x, fy = from.y - c->y, fz = from.z - c->z;
		const Real outside = fx * fx + fy * fy + fz * fz - r * r;
		if (outside <= 0.0f)
			continue;
		const Real b = 2.0f * (fx * dx + fy * dy + fz * dz);
		const Real disc = b * b - 4.0f * a * outside;
		if (disc < 0.0f)
			continue;
		const Real t = (-b - sqrtf(disc)) / (2.0f * a);
		if (t < 0.0f || t > 1.0f)
			continue;
		hit.x = from.x + dx * t;
		hit.y = from.y + dy * t;
		hit.z = from.z + dz * t;
		found = TRUE;
	}
	return found;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E178 12-06: claude_docs/pkg_shield_1206.md) the switches: rules 4 and the switch not 1 */
//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::ra3SweepOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHIELD_SWEEP_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3ShieldSphereUpdate::ra3AbsorbOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHIELD_ABSORB_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
DisabledMaskType RA3ShieldSphereUpdate::getDisabledTypesToProcess() const
{
	return ra3AbsorbOn() ? DISABLEDMASK_ALL : UpdateModule::getDisabledTypesToProcess();
}

//-------------------------------------------------------------------------------------------------
/** (R44C-7: the constructor 7245D0, E1) MaxDamage, at least 1; what it takes a frame, MaxDamage / (Duration x 15) (Duration as the data
	holds it, seconds; our frames when the importer gave none); its scan every trunc(ScanFrequency x 15) frames (15 when none) */
//-------------------------------------------------------------------------------------------------
Real RA3ShieldSphereUpdate::ra3Max() const
{
	return std::max(getRA3ShieldSphereUpdateModuleData()->m_maxDamage, 1.0f);
}

Real RA3ShieldSphereUpdate::ra3Rate() const
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	const Real frames = d->m_ra3DurationSeconds >= 0.0f ? d->m_ra3DurationSeconds * 15.0f : (Real)d->m_duration;
	return d->m_maxDamage / frames;
}

UnsignedInt RA3ShieldSphereUpdate::ra3ScanFrames() const
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	const double frames = d->m_ra3ScanFrequency >= 0.0f ? (double)d->m_ra3ScanFrequency * 15.0 : 15.0;
	return (UnsignedInt)(Int)frames;
}

//-------------------------------------------------------------------------------------------------
Coord3D RA3ShieldSphereUpdate::ra3Middle() const
{
	const Coord3D &offset = getRA3ShieldSphereUpdateModuleData()->m_ra3Offset;
	const Coord3D *at = getObject()->getPosition();
	Coord3D c;
	c.x = offset.x + at->x;
	c.y = offset.y + at->y;
	c.z = offset.z + at->z;
	return c;
}

//-------------------------------------------------------------------------------------------------
/** (R44C-7: 7731D0, E1 + E2) the ones within its radius now (from its owner's position, 2D; its ObjectFilter; not a PROJECTILE): a new
	one gets it as a protector (IN_SHIELD_SPHERE), one not seen this time is let go. In whatever order: each has its own list of protectors */
//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::ra3Scan()
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (7731D0, Uprising 0x785420; E1) round the place, and no one is left out: its owner too, whose shield takes what the shots it stops do to him
	// (742A60, 73EAE0). CSE_RA3_SHIELD_BLAST_OLD=1: Red Alert 3's leaves its owner out, as before
	const char *blastOld = CSE_LOGIC_ENV("CSE_RA3_SHIELD_BLAST_OLD");
	SimpleObjectIterator *iter = isYurikoReflectShield() || !(blastOld != nullptr && blastOld[0] == '1')
		? ThePartitionManager->iterateObjectsInRange(obj->getPosition(), getRadius(), FROM_CENTER_2D, nullptr)
		: ThePartitionManager->iterateObjectsInRange(obj, getRadius(), FROM_CENTER_2D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE))
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
			continue;
		std::map<ObjectID, UnsignedInt>::iterator it = m_ra3Protected.find(o->getID());
		if (it == m_ra3Protected.end())
		{
			RA3WeaponStatuses::protectorAdd(o, obj->getID());
			m_ra3Protected[o->getID()] = now;
		}
		else
			it->second = now;
	}
	for (std::map<ObjectID, UnsignedInt>::iterator it = m_ra3Protected.begin(); it != m_ra3Protected.end(); )
	{
		if (it->second == now)
		{
			++it;
			continue;
		}
		if (Object *o = TheGameLogic->findObjectByID(it->first))
			RA3WeaponStatuses::protectorRemove(o, obj->getID());
		m_ra3Protected.erase(it++);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::ra3DropProtected()
{
	const ObjectID me = getObject()->getID();
	for (std::map<ObjectID, UnsignedInt>::iterator it = m_ra3Protected.begin(); it != m_ra3Protected.end(); ++it)
		if (Object *o = TheGameLogic->findObjectByID(it->first))
			RA3WeaponStatuses::protectorRemove(o, me);
	m_ra3Protected.clear();
}

//-------------------------------------------------------------------------------------------------
/** (R44C-7: 73EAE0, E1) a damage to one it protects: a type it lets through (DamageTypesNotToAbsorb) -> not taken; unless its
	IgnoreInsideToInsideCheck takes the source (the Athena's satellite strike): brought by a projectile (75B330's +12) -> taken only when
	a shield caught it (+132), else a source within its radius now (3D, from its middle) -> not taken; with ALLOW_ALLIES_PROJECTTILE_GOTHROUGH
	and not caught: the projectile's or the source's an ally of its owner -> not taken; taken: what it has taken + the damage (at most
	MaxDamage), the damage what was over (+133: a blast that does not reach the owner of the shield that caught it: nothing over,
	ra3StopsShortOfOwner); TRUE when nothing was over */
//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::ra3Absorb(const Object *victim, DamageInfo *damage, ObjectID shot, Bool shotHitShield)
{
	const RA3ShieldSphereUpdateModuleData *d = getRA3ShieldSphereUpdateModuleData();
	const Object *owner = getObject();
	const DamageType type = damage->in.m_damageType;
	if (type >= 0 && type < DAMAGE_NUM_TYPES)
	{
		const char *name = DamageTypeFlags::getBitNames()[type];
		for (const AsciiString &n : d->m_notAbsorbed)
			if (name && n.compareNoCase(name) == 0)
				return FALSE;
	}
	const Object *source = TheGameLogic->findObjectByID(damage->in.m_sourceID);
	if (!(d->m_insideFilter.isSet() && source && d->m_insideFilter.matches(source, owner)))
	{
		if (shot != INVALID_ID)
		{
			if (!shotHitShield)
				return FALSE;
		}
		else if (source)
		{
			const Coord3D c = ra3Middle();
			const Real r = getRadius();
			const Coord3D *s = source->getPosition();
			const Real dz = s->z - c.z, dy = s->y - c.y, dx = s->x - c.x;
			if (r * r > (dz * dz + dy * dy) + dx * dx)
				return FALSE;
		}
	}
	if (d->m_alliesPass && !shotHitShield)
	{
		const Object *by = shot != INVALID_ID ? TheGameLogic->findObjectByID(shot) : nullptr;
		if (by && owner->getRelationship(by) == ALLIES)
			return FALSE;
		if (source && owner->getRelationship(source) == ALLIES)
			return FALSE;
	}
	const Real origAmount = damage->in.m_amount;
	const Real top = ra3Max();
	const Real taken = m_absorbed + origAmount;
	Real over = taken - top;
	m_absorbed = taken;
	if (taken - top <= 0.0f)
		over = 0.0f;
	if (taken > top)
		m_absorbed = top;
	if (shotHitShield && ra3StopsShortOfOwner(TheGameLogic->findObjectByID(shot)))
		over = 0.0f;
	if (RA3ProjectileEnd::isRestLost() && !damage->in.m_kill)	// (73EAE0, the damage's +133; 79EA50 leaves it 0)
		over = 0.0f;
	if (damage->in.m_amount > over)
		damage->in.m_amount = over;
	// (Uprising 0x7CAC80: only a hit it took whole; no longer the amount left)
	if (isYurikoReflectShield() && over <= 0.0f && shot == INVALID_ID)
		if (Object *mutableSrc = TheGameLogic->findObjectByID(damage->in.m_sourceID))
			onShieldAbsorbedDamage(mutableSrc, *damage);
	return over <= 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** (R44C-7 / NBM-11: 7D2310's protector list, E1) each protector of the victim in order: its shield (73EAE0) takes it whole -> done; its
	black hole armor (770CC0) negates it -> done (not when the victim protects itself). A kill (79EA50: its maximum health, UNRESISTABLE) is
	a damage as any other here, from no projectile: a shield with room for that much takes it, and the victim lives (the original's error, kept).
	CSE_RA3_SHIELD_KILL_OLD=1: a kill is not offered, as before */
//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::ra3Protect(Object *victim, DamageInfo *damage)
{
	const Bool absorb = ra3AbsorbOn(), negate = RA3MagneticEffectUpdate::ra3PullOn();
	if ((!absorb && !negate) || !victim || !damage || (damage->in.m_kill && !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SHIELD_KILL_OLD"))))
		return FALSE;
	const std::vector<ObjectID> *list = RA3WeaponStatuses::protectors(victim);
	if (!list || list->empty())
		return FALSE;
	const RA3ProjectileEnd *end = damage->in.m_kill ? nullptr : RA3ProjectileEnd::current();
	const ObjectID shot = end ? end->m_ra3Shot : INVALID_ID;
	const Bool hit = end ? end->m_ra3ShotHitShield : FALSE;
	const std::vector<ObjectID> ids = *list;
	const Bool self = std::find(ids.begin(), ids.end(), victim->getID()) != ids.end();
	static const NameKeyType shieldKey = NAMEKEY("RA3ShieldSphereUpdate");
	static const NameKeyType magnetKey = NAMEKEY("RA3MagneticEffectUpdate");
	for (ObjectID id : ids)
	{
		Object *p = TheGameLogic->findObjectByID(id);
		if (!p)
			continue;
		if (absorb)
			if (RA3ShieldSphereUpdate *s = findActiveShieldOn(p))
				if (s->ra3Absorb(victim, damage, shot, hit))
					return TRUE;
		if (negate && !self)
			if (RA3MagneticEffectUpdate *m = static_cast<RA3MagneticEffectUpdate *>(p->findUpdateModule(magnetKey)))
				if (m->ra3Negate(victim, damage))
					return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ShieldSphereUpdate::ra3RegisterShot(const Object *projectile)
{
	if (!projectile)
		return FALSE;
	const ObjectID id = projectile->getID();
	if (std::find(s_shots.begin(), s_shots.end(), id) != s_shots.end())
		return TRUE;
	if (s_shots.size() >= 400)
		return FALSE;
	s_shots.push_back(id);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (78E560, E1) not an IMMOBILE one's, unless it is TOPPLING (CSE_RA3_POSE_TOPPLING_OLD=1: not then either). 1.12 has it also in the frame an
	* IMMOBILE one is made. That changes nothing: its speed (6FD340, the only reader) is how far it is from there, 0 as long as it stays, and what is
	* moved topples */
//-------------------------------------------------------------------------------------------------
static Bool hasItsPoseSaved(const Object *obj, UnsignedInt now)
{
	if (obj->isKindOf(KINDOF_IMMOBILE) &&
		!(RA3WeaponStatuses::isOn(obj, "TOPPLING") && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_POSE_TOPPLING_OLD"))))
		return FALSE;
	return !(RA3ObjectExtension::poseHasSaved(obj) && RA3ObjectExtension::poseStamp(obj) == now);
}

//-------------------------------------------------------------------------------------------------
/** (SYS-2 / BOMB-9: 78E560 / 6E0030 at segment 1's end, 773080 in segment 2, E1 + E2) every object's pose, once a frame (its stamp);
	then table A's gone owners out (772840, the last in their place); each shot in the table (a gone one out the same way, looked at
	again): swept against the shields up (772EB0 / 772C40), or none up (772A30) */
//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::ra3SavePoses(UnsignedInt now)
{
	if (!ra3SweepOn() && !RA3MagneticEffectUpdate::ra3PullOn() && !RA3PhysicsBehavior::ra3NewUpdate())	// (6FD340: every speed is read from it)
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
		if (hasItsPoseSaved(o, now))
			RA3ObjectExtension::savePose(o, now);
}

/// (78E560's last step)
void RA3ShieldSphereUpdate::ra3SavePose(Object *obj, UnsignedInt now)
{
	if (!ra3SweepOn() && !RA3MagneticEffectUpdate::ra3PullOn() && !RA3PhysicsBehavior::ra3NewUpdate())
		return;
	if (hasItsPoseSaved(obj, now))
		RA3ObjectExtension::savePose(obj, now);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::ra3SweepShots()
{
	if (!ra3SweepOn())
		return;
	for (size_t i = 0; i < s_up.size(); )
	{
		if (TheGameLogic->findObjectByID(s_up[i]) == nullptr)
		{
			s_up[i] = s_up.back();
			s_up.pop_back();
		}
		else
			++i;
	}
	for (size_t i = 0; i < s_shots.size(); )
	{
		Object *shot = TheGameLogic->findObjectByID(s_shots[i]);
		RA3BezierProjectileUpdate *bezier = shot ? RA3BezierProjectileUpdate::of(shot) : nullptr;
		if (bezier != nullptr && !bezier->ra3Registered())
			bezier = nullptr;
		RA3ProjectileUpdate *proj = (shot && bezier == nullptr) ? RA3ProjectileUpdate::of(shot) : nullptr;
		if (proj != nullptr && !proj->ra3Registered())
			proj = nullptr;
		if (bezier == nullptr && proj == nullptr)
		{
			s_shots[i] = s_shots.back();
			s_shots.pop_back();
			continue;
		}
		if (!s_up.empty())
			ra3SweepShot(shot, proj, bezier);
		++i;
	}
}

//-------------------------------------------------------------------------------------------------
/** (BOMB-9: 772C40, E1 + E2) a shot's step (6DAB30 / 6E1290: DumbProjectileBehavior::ra3SweepSegment), not one under 0.0001 on every axis,
	against each shield up in table A's order (its middle with PositionOffset, its radius now: 6F5930); the last one met takes it,
	unless its owner lets an ally's through (ALLOW_ALLIES_PROJECTTILE_GOTHROUGH) and the shot is an ally's without KindOf
	ALWAYS_COLLIDE_WITH_OWN_SHIELD_SPHERES: put where it met it, HIT_SHIELD_SPHERE, its interface's 7ABC50 (ra3ShieldGoOff). (E178 12-07,
	round 48 shd48 2-2, E1 + E2) the ally test: the module's +0x20 is the shield's owner, Id_compare220 its getRelationship to the shot,
	2 = ALLIES (SHD-10 2: no more a stand-in). The last one met, not the nearest: 772C40 compares each hit with a constant FLT_MAX
	(772DC3, E2), never updated: the original's bug, kept (r48_result_A-cont 7-1; a new rule: the hit nearest the step's start) */
//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::ra3SweepShot(Object *shot, RA3ProjectileUpdate *proj, RA3BezierProjectileUpdate *bezier)
{
	Coord3D from, to;
	const Bool hasSeg = bezier != nullptr ? bezier->ra3SweepSegment(from, to) : (proj != nullptr && proj->ra3SweepSegment(from, to));
	if (!hasSeg)
		return;
	const Real ex = from.x - to.x, ey = from.y - to.y, ez = from.z - to.z;
	if (!(ex > 0.0001f || ex < -0.0001f || ey > 0.0001f || ey < -0.0001f || ez > 0.0001f || ez < -0.0001f))
		return;
	static const NameKeyType key = NAMEKEY("RA3ShieldSphereUpdate");
	RA3ShieldSphereUpdate *caught = nullptr;
	Coord3D at, middle;
	Real radius = 0.0f;
	for (size_t i = 0; i < s_up.size(); ++i)
	{
		Object *owner = TheGameLogic->findObjectByID(s_up[i]);
		RA3ShieldSphereUpdate *shield = findActiveShieldOn(owner);
		if (!shield)
			continue;
		const Coord3D c = shield->ra3Middle();
		const Real r = shield->getRadius();
		Coord3D p;
		if (ra3SegmentSphere(c, r, from, to, p))
		{
			caught = shield;
			at = p;
			middle = c;
			radius = r;
		}
	}
	if (!caught)
		return;
	const Object *owner = caught->getObject();
	const Int always = RA3GameObjectTemplate::kindOfBit("ALWAYS_COLLIDE_WITH_OWN_SHIELD_SPHERES");
	if (caught->getRA3ShieldSphereUpdateModuleData()->m_alliesPass && owner->getRelationship(shot) == ALLIES &&
		!(always >= 0 && RA3GameObjectTemplate::of(shot->getTemplate()).hasKindOfBit(always)))
		return;
	++caught->m_ra3Catches;
	const Real gx = at.x - middle.x, gy = at.y - middle.y, gz = at.z - middle.z;
	const Real gap = fabsf(sqrtf(gx * gx + gy * gy + gz * gz) - radius);
	if (gap > caught->m_ra3CatchGap)
		caught->m_ra3CatchGap = gap;
	if (ra3LogShield())
		fprintf(stderr, "[ra3shield] frame %u %s %u catches %s %u at %.1f %.1f %.1f (its middle %.1f %.1f %.1f, radius %.1f, off it %.2f; the step %.1f %.1f %.1f -> %.1f %.1f %.1f)\n",
			TheGameLogic->getFrame(), owner->getTemplate()->getName().str(), (unsigned)owner->getID(), shot->getTemplate()->getName().str(),
			(unsigned)shot->getID(), at.x, at.y, at.z, middle.x, middle.y, middle.z, radius, gap, from.x, from.y, from.z, to.x, to.y, to.z);
	if (caught->onShieldCaughtShot(shot, at))
		return;
	const ObjectID outer = s_caughtFor;
	s_caughtFor = owner->getID();
	if (bezier != nullptr)
		bezier->ra3ShieldGoOff(at, owner->getID());
	else if (proj != nullptr)
		proj->ra3ShieldGoOff(at, owner->getID());
	s_caughtFor = outer;
}

//-------------------------------------------------------------------------------------------------
ObjectID RA3ShieldSphereUpdate::s_caughtFor = INVALID_ID;
Real RA3ShieldSphereUpdate::s_blastRadius = 0.0f;
Int RA3ShieldSphereUpdate::s_blastType = 0;

/** (75B330, 995290; E1 + E2) SHIELD_WHOLE: from where the shot is, at least 1 wide. A damage that comes later (a nugget's delay): not asked.
	Before (=1): what the shield has no room for goes through whatever the blast reaches */
Bool RA3ShieldSphereUpdate::ra3StopsShortOfOwner(const Object *shot)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHIELD_WHOLE_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return FALSE;
	const Object *owner = s_caughtFor != INVALID_ID ? TheGameLogic->findObjectByID(s_caughtFor) : nullptr;
	if (owner == nullptr || shot == nullptr)
		return FALSE;
	return !RA3WeaponVictims::ra3BlastReaches(s_blastType, owner, *shot->getPosition(), s_blastRadius > 1.0f ? s_blastRadius : 1.0f);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: since when, till when, what it has taken */
//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;	// CustomSageEngine (rules 4, E178 12-06, R44C-7) 2: its scan's count, the ones it protects
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_started );
	xfer->xferUnsignedInt( &m_until );
	xfer->xferReal( &m_absorbed );
	if (version >= 2)
	{
		xfer->xferUnsignedInt( &m_ra3ScanCount );
		UnsignedShort count = (UnsignedShort)m_ra3Protected.size();
		xfer->xferUnsignedShort( &count );
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_ra3Protected.clear();
			for (UnsignedShort k = 0; k < count; ++k)
			{
				ObjectID id = INVALID_ID;
				UnsignedInt seen = 0;
				xfer->xferObjectID( &id );
				xfer->xferUnsignedInt( &seen );
				m_ra3Protected[id] = seen;
			}
		}
		else
			for (std::map<ObjectID, UnsignedInt>::iterator it = m_ra3Protected.begin(); it != m_ra3Protected.end(); ++it)
			{
				ObjectID id = it->first;
				xfer->xferObjectID( &id );
				xfer->xferUnsignedInt( &it->second );
			}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldSphereUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	const ObjectID id = getObject()->getID();
	if (m_until != 0 && std::find(s_up.begin(), s_up.end(), id) == s_up.end())
		s_up.push_back(id);
}
