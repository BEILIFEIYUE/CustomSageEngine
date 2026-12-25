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

#define DEFINE_DAMAGE_NAMES
#define DEFINE_DEATH_NAMES

#include "GameLogic/Module/RA3DamageDynamicsCollide.h"
#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include <algorithm>

namespace
{
void parseWeaponFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}
} // namespace

void RA3DamageDynamicsCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxMagnitude", INI::parseReal, nullptr, offsetof(RA3DamageDynamicsCollideModuleData, m_maxMagnitude) },
		{ "DamageAmount", INI::parseReal, nullptr, offsetof(RA3DamageDynamicsCollideModuleData, m_damageAmount) },
		{ "DamageRadius", INI::parseReal, nullptr, offsetof(RA3DamageDynamicsCollideModuleData, m_damageRadius) },
		{ "DamageType", INI::parseIndexList, DamageTypeFlags::getBitNames(), offsetof(RA3DamageDynamicsCollideModuleData, m_damageType) },
		{ "DeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3DamageDynamicsCollideModuleData, m_deathType) },
		{ "KillSelfOnImpact", INI::parseBool, nullptr, offsetof(RA3DamageDynamicsCollideModuleData, m_killSelfOnImpact) },
		{ "DamageFilter", parseWeaponFilter, nullptr, offsetof(RA3DamageDynamicsCollideModuleData, m_damageFilter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3DamageDynamicsCollide::RA3DamageDynamicsCollide(Thing *thing, const ModuleData *moduleData)
	: CollideModule(thing, moduleData)
{
}

RA3DamageDynamicsCollide::~RA3DamageDynamicsCollide() {}

void RA3DamageDynamicsCollide::onCollide(Object *other, const Coord3D *, const Coord3D *)
{
	Object *obj = getObject();
	if (!obj || obj->isEffectivelyDead())
		return;
	const RA3DamageDynamicsCollideModuleData *d = getRA3DamageDynamicsCollideModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_lastImpactFrame == now)
		return;

	// (0x7E8CB0: only while its dynamics run, and not against another one; what it hits takes the damage, all of it from MaxMagnitude
	// on, and with OnlyKillOwnerWhenTriggered it dies)
	if (RA3WeaponStatuses::isOn(obj, "DYNAMICS_SIMULATION_ACTIVE"))
	{
		if (other != nullptr && RA3WeaponStatuses::isOn(other, "DYNAMICS_SIMULATION_ACTIVE"))
			return;
		if (other != nullptr && d->m_damageAmount > 0.0f && !other->isEffectivelyDead())
		{
			DamageInfo hit;
			hit.in.m_damageType = d->m_damageType;
			hit.in.m_deathType = d->m_deathType;
			hit.in.m_sourceID = obj->getID();
			hit.in.m_amount = d->m_damageAmount;
			other->attemptDamage(&hit);
		}
		if (d->m_killSelfOnImpact)
			obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		return;
	}

	PhysicsBehavior *phys = obj->getPhysics();
	RA3PhysicsBehavior *ra3Phys = RA3PhysicsBehavior::of(obj);
	const Bool isFlung = RA3WeaponStatuses::isOn(obj, "FLUNG_INTO_AIR") || (ra3Phys && ra3Phys->ra3InFlight());
	if (!isFlung)
		return;

	m_lastImpactFrame = now;
	Real speed = phys ? phys->getVelocityMagnitude() * (Real)LOGICFRAMES_PER_SECOND : d->m_maxMagnitude;
	if (speed <= 0.0f)
		speed = d->m_maxMagnitude;

	if (d->m_damageAmount > 0.0f)
	{
		const Real maxMag = std::max(1.0f, d->m_maxMagnitude);
		const Real scale = std::min(speed, maxMag) / maxMag;
		DamageInfo dmg;
		dmg.in.m_damageType = d->m_damageType;
		dmg.in.m_deathType = d->m_deathType;
		dmg.in.m_sourceID = obj->getID();
		dmg.in.m_amount = d->m_damageAmount * scale;

		if (d->m_damageRadius > 0.0f)
		{
			PartitionFilterAlive filterAlive;
			PartitionFilter *filters[] = { &filterAlive, nullptr };
			ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), d->m_damageRadius, FROM_CENTER_2D, filters);
			MemoryPoolObjectHolder hold(iter);
			for (Object *u = iter->first(); u; u = iter->next())
			{
				if (u == obj || u->isEffectivelyDead())
					continue;
				if (d->m_damageFilter.isSet() && !d->m_damageFilter.matches(u, obj))
					continue;
				u->attemptDamage(&dmg);
			}
		}
		else if (other && other != obj && !other->isEffectivelyDead())
		{
			if (!d->m_damageFilter.isSet() || d->m_damageFilter.matches(other, obj))
				other->attemptDamage(&dmg);
		}

		RA3WeaponStatuses::set(obj, "FLUNG_INTO_AIR", FALSE);
		if (d->m_killSelfOnImpact)
			obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	}
	else if (other == nullptr)
	{
		RA3WeaponStatuses::set(obj, "FLUNG_INTO_AIR", FALSE);
	}
}

void RA3DamageDynamicsCollide::crc(Xfer *xfer) { CollideModule::crc(xfer); }
void RA3DamageDynamicsCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CollideModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_lastImpactFrame);
}
void RA3DamageDynamicsCollide::loadPostProcess() { CollideModule::loadPostProcess(); }
