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


// RA3MetaImpactNugget.cpp -- see RA3MetaImpactNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3MetaImpactNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageAssetManager.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

// CustomSageEngine (rules 4, E145 12-04, the weapon package one: the shock wave's K-1..K-4; claude_docs/wpnpkg_1204.md; r46_result_B 3-(4),
// r45_result_C-cont 8.3) each part with its _OLD switch (=1: as before)
static Bool ra3ShockKindsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_KINDS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
static Bool ra3ShockSourceOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_SOURCE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
static Bool ra3ShockResistOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_RESIST_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
static Bool ra3ShockFaceOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_FACE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/// (rules 4, E154 12-05, the package 10 B4: NUG-11 / R44C-14; 7BEF50) CSE_RA3_SHOCK_ARC_OLD=1: the arc about the shooter's facing, as before
static Bool ra3ShockArcOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_ARC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/// CustomSageEngine (rules 4, E244 12-13, the third cycle's group 2 no. 19 SHOCK_CENTRE: R50T-2) CSE_RA3_SHOCK_CENTRE_OLD=1: a MetaImpact fired straight
/// takes its victims about where it hit, as before
static Bool ra3ShockCentreOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_CENTRE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/// CustomSageEngine (rules 4, E258 12-14, the fourth cycle's no. 8 SHOCK_QUERY: R51-68) under SHOCK_CENTRE's new way, CSE_RA3_SHOCK_QUERY_OLD=1: the
/// victims about the shooter alone, as SHOCK_CENTRE before
static Bool ra3ShockQueryOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_QUERY_OLD");
	return ra3ShockCentreOn() && !(old != nullptr && old[0] == '1');
}
/// CustomSageEngine (rules 4, E258 12-14, the fourth cycle's no. 8 under SHOCK_ARC: R51-61) SHOCK_ARC's new way, CSE_RA3_SHOCK_ARC_AXIS_OLD=1: on the
/// hit, the 2-D facing, as SHOCK_ARC before
static Bool ra3ShockArcAxisOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_ARC_AXIS_OLD");
	return ra3ShockArcOn() && !(old != nullptr && old[0] == '1');
}
/// CustomSageEngine (rules 4, E270 12-16, the fifth cycle's no. 6 under SHOCK_ARC_AXIS: R52-24 = R52B-22, 7BEF50's axis = the record's +8 less the
/// +4 object's place, the kamikaze's +8 its own place on a unit as at a place, E2; R51TE-9's 10 / 10, E3) SHOCK_ARC_AXIS's new way,
/// CSE_RA3_SHOCK_ARC_SELF_OLD=1: a flyer's arc on a unit with its vertex at the unit, its axis from the flyer to it, as before
static Bool ra3ShockArcSelfOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_ARC_SELF_OLD");
	return ra3ShockArcAxisOn() && !(old != nullptr && old[0] == '1');
}
/// (E258) CSE_RA3_SHOCK_CENTRE_LOG=1: SHOCK_QUERY's shooter circle too (prints only, an existing name)
static Bool ra3ShockCentreLog()
{
	static const Bool on = getenv("CSE_RA3_SHOCK_CENTRE_LOG") != nullptr && getenv("CSE_RA3_SHOCK_CENTRE_LOG")[0] == '1';
	return on;
}
/// CustomSageEngine (rules 4, E258 12-14, under SHOCK_ARC: R51-61 = R51E-97, 7BEF50 with the axis 0 takes the +4 object's matrix column 0, E1 (cp27 /
/// phy44, r50_result_D-cont R50-43); the data: JapanFinalSquadronAircraft's BezierProjectile ORIENT_TO_FLIGHT_PATH, E2) source's 3-D X axis
/// (unit length): its matrix's X column, which a flight that orients to its path turns itself (7B08D0). Only where the flight does not
/// (CSE_RA3_SELF_FLIGHT_OLD=1 or CSE_RA3_SHOCK_NOSE_OLD=1): the last step's way (RA3BezierProjectileUpdate::ra3FlightAxis)
static Bool ra3SourceXAxis(const Object *source, Coord3D &axis)
{
	if (source == nullptr)
		return FALSE;
	if (RA3BezierProjectileUpdate::ra3FlightAxis(source, axis))
		return TRUE;
	const Vector3 x = source->getTransformMatrix()->Get_X_Vector();
	const Real l2 = x.X * x.X + x.Y * x.Y + x.Z * x.Z;
	if (l2 <= 1e-8f)
		return FALSE;
	const Real l = sqrtf(l2);
	axis.x = x.X / l;
	axis.y = x.Y / l;
	axis.z = x.Z / l;
	return TRUE;
}
/// (E145 12-04) CSE_RA3_EFFECTS=2: each throw's numbers too (prints only)
static Bool ra3ShockLog()
{
	static const Bool on = getenv("CSE_RA3_EFFECTS") != nullptr && getenv("CSE_RA3_EFFECTS")[0] == '2';
	return on;
}
/// (rules 4, E145 12-04, K-3; GOA-2 / G2-2: the GameObject's +0xE0, 778D00 / 7175A0 E1) the object's ShockwaveResistance (the
/// schema's default 0; the data: 90 for 70 objects, 120 for the 6 repair drones), from its GameObject (each template once)
/*static*/ Real RA3MetaImpactNugget::shockResistanceOf(const Object *obj)
{
	if (obj == nullptr || TheSageAssetManager == nullptr)
		return 0.0f;
	struct Known
	{
		AsciiString name;
		Real value;
	};
	static std::map<const ThingTemplate *, Known> s_known;
	const ThingTemplate *t = obj->getTemplate();
	const std::map<const ThingTemplate *, Known>::const_iterator it = s_known.find(t);
	if (it != s_known.end() && it->second.name == t->getName())
		return it->second.value;
	Real value = 0.0f;
	SageAssetManager *mgr = SageAssetManager::forEngineName(t->getName().str());
	if (mgr != nullptr)
	{
		Sage::ScopedGame sg(mgr->game());
		Sage::AssetDatabase &db = mgr->database();
		const Sage::Asset *listed = mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str());
		const Sage::Asset *go = listed != nullptr ? db.find(listed->typeId, listed->instanceId) : nullptr;
		if (go != nullptr && db.ensureData(go))
			value = Sage::TokenObject::root(*go).getNumber("ShockwaveResistance");
	}
	Known &k = s_known[t];
	k.name = t->getName();
	k.value = value;
	return value;
}
/// (rules 4, E145 12-04, K-3) the attribute type RESIST_KNOCKBACK (the schema's order, E2)
static const Int RA3_RESIST_KNOCKBACK = 10;

/// CustomSageEngine (rules 4, E252 12-14, the fourth cycle's no. 2 DELAY_THROWGATE: R51-40 = R51D-4, r51_result_D 3: 78E360 gives the body its damage
/// only while +0x471 bit 0 (counted dead) is not set, then calls 778D00 when it still is not set or the record's push (+0x58) is above 0
/// (78E3A1-78E3D6, BE8B30 = 0.0), E2; 778D00 asks the push, +0x5C and the physics, the heavy branch (7175A0) and RESIST_KNOCKBACK, no
/// container, air nor dead gate, E1) under DELAY_RECORD, CSE_RA3_DELAY_THROWGATE_OLD not 1: a recorded throw at its frame throws one dead
/// (the record's own damage too) as any other (ShockEffect::ra3ThrowRecorded); without physics none, as before. (E274 12-18, R52-45 =
/// R52A-40, 771430-7714A0, E2: 771420 does not throw riders of a non-HORDE outermost container either -- promoted final, Red Alert 3 has no
/// HORDE)
static Bool ra3DelayThrowGateOn()
{
	if (!RA3WeaponEffectNugget::delayRecordOn())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_DELAY_THROWGATE_OLD");
	return !(old != nullptr && old[0] == '1');
}


void RA3MetaImpactNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
	m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
	m_taperOff = SageBinaryBinder::iniQuantizeNum(spec.shockTaperOff);
	if (spec.hasArc)
	{
		m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
		m_arcInverted = spec.arcInverted ? TRUE : FALSE;
	}
	m_zMult = SageBinaryBinder::iniQuantizeNum(spec.zMult);
	m_skipStunned = spec.skipStunned ? TRUE : FALSE;
	m_forbidStunned = spec.forbidStunned;
	m_inverted = spec.shockInverted ? TRUE : FALSE;
	if (!spec.secondFilter.empty())
		m_killFilter.parseString(spec.secondFilter.c_str());
}

/// (NUG-11 / R44C-14; 7BEF50) whether the victim is in the arc about the way from the source to the hit
Bool RA3MetaImpactNugget::arcTakes(const Object *victim, const Object *source, const Coord3D *at) const
{
	const Real arc = m_arc * PI / 180.0f;
	if (at == nullptr || arc >= 0.99f * 2.0f * PI)
		return TRUE;
	// CustomSageEngine (rules 4, E270 12-16, the fifth cycle's no. 6 SHOCK_ARC_SELF: R52-24 = R52B-22, E2 + E3) the source a ProjectileSelf
	// flyer going off (the Final Squadron's plane): the vertex is the flyer's own place, on a unit as at a place, so the axis is
	// its nose (below: the two the same -> ra3SourceXAxis; R52B-21: 7B08D0 writes it from the step before). Who is asked: those about where
	// it hit, which is the flyer's own place for a shot at a place (7B0420: its request has its place and no target; the only one the
	// data has: the strafe aims at places), as RA3ProjectileNugget hands it on. CSE_RA3_SHOCK_ARC_SELF_OLD=1: the vertex where it hit, as before
	if (source != nullptr && RA3BezierProjectileUpdate::isDetonating() && RA3BezierProjectileUpdate::of(source) != nullptr && ra3ShockArcSelfOn())
		at = source->getPosition();
	const Real vx = victim->getPosition()->x - at->x, vy = victim->getPosition()->y - at->y, vz = victim->getPosition()->z - at->z;
	const Real v2 = vx * vx + vy * vy + vz * vz;
	if (v2 <= 1e-4f)
		return TRUE;
	Real ux = 0.0f, uy = 0.0f, uz = 0.0f, u2 = 0.0f;
	if (source != nullptr)
	{
		ux = at->x - source->getPosition()->x;
		uy = at->y - source->getPosition()->y;
		uz = at->z - source->getPosition()->z;
		u2 = ux * ux + uy * uy + uz * uz;
	}
	// CustomSageEngine (rules 4, E258 12-14, SHOCK_ARC_AXIS under SHOCK_ARC: R51-61, E1) on the hit: the source's 3-D X axis (ra3SourceXAxis), not
	// its 2-D facing. CSE_RA3_SHOCK_ARC_AXIS_OLD=1: the 2-D facing, as before
	Coord3D ra3Axis;
	if (u2 <= 1e-8f && ra3ShockArcAxisOn() && ra3SourceXAxis(source, ra3Axis))
	{
		ux = ra3Axis.x;
		uy = ra3Axis.y;
		uz = ra3Axis.z;
		u2 = 1.0f;
	}
	else if (u2 <= 1e-8f)
	{
		const Coord3D *f = source != nullptr ? source->getUnitDirectionVector2D() : victim->getUnitDirectionVector2D();
		ux = f->x;
		uy = f->y;
		uz = 0.0f;
		u2 = 1.0f;
	}
	const Bool in = (ux * vx + uy * vy + uz * vz) >= sqrtf(u2 * v2) * DETMATH_cosf(arc);
	return m_arcInverted ? !in : in;
}

/// CSE_RA3_SHOCK_WAVE_OLD=1 (and Command & Conquer 3): whom the wave reaches and how it throws them as before (RA3MetaImpactNuggetOld.inl)
static Bool ownWave()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_WAVE_OLD");
	return RA3WeaponEffectNugget::landsOwn() && !(old != nullptr && old[0] == '1');
}

/** 79C240 (E1): no STRUCTURE and no HORDE; its middle within the radius, in 3D, of the projectile, else of whose shot it is; a
	* ShockwaveResistance below 100 and not above the wave's amount; a dead one only when it was hurt last in this very frame (the shot that
	* throws it killed it); then as any nugget. (Not in the data: CyclonicFactor, without which the radius is asked; OnlyWhenJustDied) */
Bool RA3MetaImpactNugget::takes(const RA3WeaponHitContext &hit, const Object *victim) const
{
	if (!ownWave())
		return RA3WeaponEffectNugget::takes(hit, victim);
	const Object *shot = TheGameLogic->findObjectByID(hit.sourceID);
	const Object *about = shot != nullptr && shot->isKindOf(KINDOF_PROJECTILE) ? shot : attackerOf(hit);
	return waveTakes(about, victim) && RA3WeaponEffectNugget::takes(hit, victim);
}

Bool RA3MetaImpactNugget::targetsFrom(const Object *source, const Object *victim) const
{
	return !ownWave() || Sage::isUprisingData() || !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SHOCK_LEGAL_OLD")) || waveTakes(source, victim);
}

Bool RA3MetaImpactNugget::waveTakes(const Object *about, const Object *victim) const
{
	static const Int s_horde = RA3GameObjectTemplate::kindOfBit("HORDE");
	if (victim == nullptr || victim->isKindOf(KINDOF_STRUCTURE) || RA3GameObjectTemplate::of(victim->getTemplate()).hasKindOfBit(s_horde))
		return FALSE;
	if (about == nullptr)
		return FALSE;
	const Coord3D &v = *victim->getPosition(), &a = *about->getPosition();
	const Real dx = v.x - a.x, dy = v.y - a.y, dz = v.z - a.z;
	if (dz * dz + dy * dy + dx * dx > m_radius * m_radius)
		return FALSE;
	const Real resistance = shockResistanceOf(victim);
	if (resistance >= 100.0f || resistance > m_amount)
		return FALSE;
	if (victim->isEffectivelyDead())
	{
		const BodyModuleInterface *body = victim->getBodyModule();
		const UnsignedInt *hurt = body != nullptr ? body->getLastDamageTimestamp() : nullptr;
		if (hurt == nullptr || *hurt < TheGameLogic->getFrame())
			return FALSE;
	}
	if (m_forbidStunned != 0)
		if (const Drawable *draw = victim->getDrawable())
		{
			const ModelConditionFlags &is = draw->getModelConditionFlags();
			if (((m_forbidStunned & 1) && is.test(MODELCONDITION_STUNNED)) || ((m_forbidStunned & 2) && is.test(MODELCONDITION_STUNNED_STANDING_UP)) ||
					((m_forbidStunned & 4) && is.test(MODELCONDITION_STUNNED_FLAILING)))
				return FALSE;
		}
	return TRUE;
}

/** 7BEEF0, 7BEF50 (E1): the object the shot is on, when it takes it; then all round it, itself once more. Round a place: the radius, at least
	* 1, less the bounding sphere (the test is always this one); all but the INERT it takes; and its arc */
void RA3MetaImpactNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (!ownWave())
	{
		executeOnImpactOld(hit);
		return;
	}
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	const ObjectID creditID = creditOf(source, hit.sourceID);
	Object *target = hit.primaryVictimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	const Coord3D *place = target != nullptr ? target->getPosition() : hit.impactPos;
	if (place == nullptr)
		return;
	const Coord3D at = *place;
	reachEach(hit, [&](const Callback &f)
	{
		if (target != nullptr)
		{
			if (takes(hit, target))
				f(target, 0.0f, source, creditID, &at);
			if (m_radius <= 0.0f)
				return;
		}
		const Object *shooter = attackerOf(hit);
		const Bool wholeCircle = m_arc >= 0.99f * 360.0f;
		for (Object *o : ra3AllWithin(at, m_radius < 1.0f ? 1.0f : m_radius, 3))
			if (!o->isKindOf(KINDOF_INERT) && takes(hit, o) && (wholeCircle || (shooter != nullptr && arcTakes(o, shooter, &at))))
				f(o, 0.0f, source, creditID, &at);
	}, [&](Object *victim, Real, Object *owner, ObjectID, const Coord3D *)
	{
		// (a delayed one: its record at its frame)
		if (const RA3FixedVictim *play = ra3TakePlaying())
		{
			if (play->rec == RA3FixedVictim::REC_THROW)
				push(victim, play->vel, play->at);
			return;
		}
		hitBy(owner, victim);
	});
}

/** 7ADC50, 742E30 (E1): one that KillObjectFilter takes is killed; one with RESIST_KNOCKBACK draws a number of 0 .. 0.999 and stands if that
	* is no more than it. Else it is pushed the way from the weapon's owner (a warhead's is the projectile) to its own middle, half its height
	* up; with InvertShockWave the way back; straight up when the two are one. No owner any more: nothing. (Not in the data: CyclonicFactor,
	* ShockWaveClearRadius, FlipDirection, ShockWaveSpeed) */
void RA3MetaImpactNugget::hitBy(const Object *owner, Object *victim) const
{
	RA3FixedVictim *record = ra3RecordingNow();
	if (owner != nullptr && m_killFilter.isSet() && m_killFilter.matches(victim, owner))
	{
		if (record != nullptr)
			record->rec = RA3FixedVictim::REC_REFUSED;
		victim->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);	// (at once, also when the push itself is a record for later)
		return;
	}
	Real resist = 0.0f;
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(victim);
	if (pool != nullptr && pool->fold(RA3_RESIST_KNOCKBACK, resist) && GameLogicRandomValueReal(0.0f, 0.999f) <= resist)
		return;
	if (owner == nullptr)
		return;
	const Coord3D from = *owner->getPosition();
	Coord3D way = *victim->getPosition();
	way.z += victim->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
	way.sub(from);
	if (m_inverted)
		way.scale(-1.0f);
	const Real tiny = 0.0001f;
	if (fabsf(way.x) <= tiny && fabsf(way.y) <= tiny && fabsf(way.z) <= tiny)
		way.set(0.0f, 0.0f, 1.0f);
	if (record != nullptr)
	{
		record->rec = RA3FixedVictim::REC_THROW;
		record->vel = way;
		record->at = from;
		record->hasAt = TRUE;
		record->ballistic = TRUE;
		return;
	}
	RA3ObjectExtension::Shock shock;		// (79EA10) not one that is in its own AI's update
	shock.way = way;
	shock.from = from;
	shock.amount = m_amount;
	shock.radius = m_radius;
	shock.taperOff = m_taperOff;
	shock.zMult = m_zMult;
	if (!RA3ObjectExtension::keepsShock(victim, shock))
		push(victim, way, from);
}

/*static*/ void RA3MetaImpactNugget::pushBy(Object *victim, const RA3ObjectExtension::Shock &shock)
{
	RA3MetaImpactNugget wave;
	wave.m_amount = shock.amount;
	wave.m_radius = shock.radius;
	wave.m_taperOff = shock.taperOff;
	wave.m_zMult = shock.zMult;
	wave.push(victim, shock.way, shock.from);
}

/** 778D00 (E1): the push itself. Not without physics, nor with a ShockwaveResistance of 100, nor with RESIST_KNOCKBACK 1 or more. Infantry
	* turns its face to where it comes from. Its speed: ShockWaveAmount a second, less its resistance, times 1 - distance / radius +
	* ShockWaveTaperOff, at most 1 and with no least; the upward part times ShockWaveZMult. Then it flails (757950) and its AI hears of it.
	* (Not here: the drawable's sound 23, 778D45, whose name is not made out) */
void RA3MetaImpactNugget::push(Object *victim, const Coord3D &way, const Coord3D &from) const
{
	const Real amount = m_amount * (1.0f / LOGICFRAMES_PER_SECOND);
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(victim);
	if (amount <= 0.0f || m_radius <= 0.0f || physics == nullptr || shockResistanceOf(victim) >= 100.0f)
		return;
	Real resist = 0.0f;
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(victim);
	if (pool == nullptr || !pool->fold(RA3_RESIST_KNOCKBACK, resist))
		resist = 0.0f;
	if (resist >= 1.0f)
		return;
	if (victim->isKindOf(KINDOF_INFANTRY))
		victim->setOrientation(DETMATH_atan2f(-way.y, -way.x));
	Coord3D v = way;
	v.normalize();
	const Coord3D &p = *victim->getPosition();
	const Real dx = p.x - from.x, dy = p.y - from.y, dz = p.z - from.z;
	Real taper = 1.0f - sqrtf(dz * dz + dy * dy + dx * dx) / m_radius + m_taperOff;
	if (taper > 1.0f)
		taper = 1.0f;
	const Real speed = (1.0f - resist) * amount * taper;
	v.x *= speed;
	v.y *= speed;
	v.z = m_zMult * (v.z * speed);
	if (ra3ShockLog())
		fprintf(stderr, "[ra3effects]   shock %s %u%s: from %.1f %.1f %.1f, taper %.3f, velocity %.3f %.3f %.3f\n", victim->getTemplate()->getName().str(),
			(unsigned)victim->getID(), victim->isEffectivelyDead() ? " (dead)" : "", from.x, from.y, from.z, taper, v.x, v.y, v.z);
	physics->ra3LaunchWithVelocity(v, nullptr, nullptr, FALSE);
	fallDown(victim, physics);
}

/// its state in the air, lying and getting up: by its physics' own data. (CSE_RA3_KNOCKDOWN_NODISABLE_OLD=1, the old physics: this one counts)
void RA3MetaImpactNugget::fallDown(Object *victim, RA3PhysicsBehavior *physics) const
{
	const UnsignedInt flight = physics->ra3FlightFramesLeft();
	// (778D00, 757950, E1) it flails first, then its physics refuses it when what it is in has a ShockwaveResistance of 100: the three looks go
	// again, only the flight stays. CSE_RA3_KNOCK_CONTAINED_OLD=1: it flails all the same
	const char *old = CSE_LOGIC_ENV("CSE_RA3_KNOCK_CONTAINED_OLD");
	const Bool first = RA3PhysicsBehavior::ra3NewUpdate() && Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
	if (first)
		victim->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
	physics->setStunned(TRUE);
	if (!RA3PhysicsBehavior::ra3StunKeepsFrames())
	{
		victim->clearModelConditionState(MODELCONDITION_STUNNED);
		victim->clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
	}
	if (!first)
		victim->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
	const UnsignedInt until = TheGameLogic->getFrame() + flight + m_stunTime + m_standTime;
	const Bool wasDisabled = victim->isDisabled();
	if (!RA3ObjectExtension::knockNoDisableOn() && victim->getDisabledUntil(DISABLED_PARALYZED) < until)
		victim->setDisabledUntil(DISABLED_PARALYZED, until);
	if (!RA3PhysicsBehavior::ra3NewUpdate())
	{
		RA3ObjectExtension::setStandUpFrame(victim, until > m_standTime ? until - m_standTime : until);
		RA3ObjectExtension::setKnockdownUntil(victim, until);
	}
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
		ai->ra3KnockWake();
	if (!wasDisabled && victim->getDrawable())
		victim->getDrawable()->clearTintStatus(TINT_STATUS_DISABLED);
}

#include "RA3MetaImpactNuggetOld.inl"
