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
#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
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

/** Uprising's 7E8CB0 (E2), only while its dynamics run, and not against another one whose do. With OnlyKillOwnerWhenTriggered it dies, by the nugget's
	* types, and nothing else is hurt. Else what it hits, if it hits a thing: a SIMPLE_OBJECT_PROP that a contact would knock off (EnableDynamicsCollide, not
	* bouncing yet) is killed by those types; any other takes the damage. All of it: its share, how much the contact changes the speed of MaxMagnitude, 10, is all but for a graze
	* (RA3DynamicsUpdate.cpp's head). A _FlingableProp has two nuggets, 300 CRUSH and OnlyKillOwnerWhenTriggered, here in one: what it hits takes the first's,
	* then it dies by the second. GGC_RAU_THROWN_HURTS_OLD=1: it only dies.
	* GGC_RAU_DYNAMICS_DAMAGE_OLD=1: both hurt, and one thrown by a shock wave hurts what is round it */
void RA3DamageDynamicsCollide::hitWith(const RA3DamageDynamicsCollideModuleData &nugget, Object *other)
{
	Object *obj = getObject();
	if (!RA3WeaponStatuses::isOn(obj, "DYNAMICS_SIMULATION_ACTIVE") || (other != nullptr && RA3WeaponStatuses::isOn(other, "DYNAMICS_SIMULATION_ACTIVE")))
		return;
	if (nugget.m_killSelfOnImpact)
	{
		// (m_damageAmount is a nugget's without OnlyKillOwnerWhenTriggered: the importer)
		if (nugget.m_damageAmount > 0.0f && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RAU_THROWN_HURTS_OLD")))
			hurts(nugget, other);
		obj->kill(nugget.m_damageType, nugget.m_deathType);
		return;
	}
	hurts(nugget, other);
}

/// (0x7E8D50) what it hits, if it hits a thing
void RA3DamageDynamicsCollide::hurts(const RA3DamageDynamicsCollideModuleData &nugget, Object *other)
{
	Object *obj = getObject();
	if (other == nullptr || other->isEffectivelyDead())
		return;
	static const Int s_bouncing = ModelConditionFlags::getSingleBitFromName("EXPLODED_BOUNCING");
	static const NameKeyType s_knockedOff = NAMEKEY("RA3EnableDynamicsCollide");
	const Drawable *draw = other->getDrawable();
	const Bool bounces = s_bouncing >= 0 && draw != nullptr && draw->getModelConditionFlags().test((ModelConditionFlagType)s_bouncing);
	if (RA3GameObjectTemplate::isNamedKindOf(other->getTemplate(), "SIMPLE_OBJECT_PROP") && !bounces && other->findUpdateModule(s_knockedOff) != nullptr)
	{
		other->kill(nugget.m_damageType, nugget.m_deathType);
		return;
	}
	DamageInfo hit;
	hit.in.m_damageType = nugget.m_damageType;
	hit.in.m_deathType = nugget.m_deathType;
	hit.in.m_sourceID = obj->getID();
	hit.in.m_amount = nugget.m_damageAmount;
	other->attemptDamage(&hit);
}

void RA3DamageDynamicsCollide::onCollide(Object *other, const Coord3D *, const Coord3D *)
{
	Object *obj = getObject();
	if (!obj || obj->isEffectivelyDead())
		return;
	const RA3DamageDynamicsCollideModuleData *d = getRA3DamageDynamicsCollideModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_lastImpactFrame == now)
		return;

	const char *old = GGC_LOGIC_ENV("GGC_RAU_DYNAMICS_DAMAGE_OLD");
	if (!(old != nullptr && old[0] == '1'))
	{
		hitWith(*d, other);
		return;
	}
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
