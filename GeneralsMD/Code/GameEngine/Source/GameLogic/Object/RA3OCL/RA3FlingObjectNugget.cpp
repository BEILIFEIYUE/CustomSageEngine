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

// ---------------------------------------------------------------------------
// RA3FlingObjectNugget.cpp -- Standalone 1:1 FlingObjectNugget for Red Alert 3
// & Uprising ObjectCreationList (AssetTypeObjectCreationList.xsd,
// TypeId=0x8F46C9E2, exec=0x007799B0 -> 0x0075D740).
// Launches via native RA3ProjectileUpdate or RA3PhysicsBehavior (no synthetic
// RA3FlungUpdate module).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingFactory.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3FlingObjectNugget.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/TerrainLogic.h"

#include <cmath>
#include "WWMath/DetMath.h"

namespace
{
Bool ra3FlingPrimaryOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FLING_PRIMARY_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
/// GGC_RA3_FLING_THROWER_OLD=1: round the second place when there is one, for the thrower's player's own team, with the thrower as its producer, and thrown as
/// late as InitialDelay says whatever it is
Bool ra3FlingThrowerOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FLING_THROWER_OLD");
	return ra3FlingPrimaryOn() && !(v != nullptr && v[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3FlingObjectNugget::RA3FlingObjectNugget()
{
	m_offset.zero();
}

//-------------------------------------------------------------------------------------------------
void RA3FlingObjectNugget::launchFlungObject(Object *obj, const Coord3D &to) const
{
	if (RA3ProjectileUpdate *proj = RA3ProjectileUpdate::of(obj))
	{
		proj->ra3LaunchFlung(to, m_speed, m_initialDelay);
	}
	else if (RA3PhysicsBehavior *phys = RA3PhysicsBehavior::of(obj))
	{
		phys->ra3LaunchFlung(to, m_speed, m_initialDelay);
	}
	else
	{
		obj->setPosition(&to);
	}
}

//-------------------------------------------------------------------------------------------------
Object *RA3FlingObjectNugget::create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real /*angle*/, UnsignedInt /*lifetimeFrames*/) const
{
	if (!primary)
		return nullptr;
	const ThingTemplate *tt = TheThingFactory ? TheThingFactory->findTemplate(m_objectName) : nullptr;
	if (!tt)
		return nullptr;
	Team *team = primaryObj && primaryObj->getControllingPlayer()
		? primaryObj->getControllingPlayer()->getDefaultTeam()
		: ThePlayerList->getNeutralPlayer()->getDefaultTeam();

	const Coord3D &target = secondary ? *secondary : *primary;
	if (ra3FlingPrimaryOn() && !ra3FlingThrowerOn())
		return createRetail(tt, team, primaryObj, target);
	if (ra3FlingPrimaryOn())
	{
		// (75D740, E1) round the first place alone; for the very team whoever throws it is in
		Team *own = primaryObj != nullptr ? const_cast<Object *>(primaryObj)->getTeam() : nullptr;
		return createRetail(tt, own != nullptr ? own : team, primaryObj, *primary);
	}

	Object *first = nullptr;
	for (Int i = 0; i < m_count; ++i)
	{
		const Real a = GameLogicRandomValueReal(m_angleMin, m_angleMax) * PI / 180.0f;
		const Real d = GameLogicRandomValueReal(m_distanceMin, m_distanceMax);
		Coord3D from;
		from.x = target.x + DETMATH_cosf(a) * d + m_offset.x;
		from.y = target.y + DETMATH_sinf(a) * d + m_offset.y;
		from.z = TheTerrainLogic->getGroundHeight(target.x, target.y) + m_offset.z;
		const Real la = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real ld = GameLogicRandomValueReal(m_landMin, m_landMax);
		Coord3D to;
		to.x = target.x + DETMATH_cosf(la) * ld;
		to.y = target.y + DETMATH_sinf(la) * ld;
		to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
		Object *obj = TheThingFactory->newObject(tt, team);
		if (!obj)
			continue;
		obj->setProducer(primaryObj);
		obj->setPosition(&from);
		obj->setOrientation(DETMATH_atan2f(to.y - from.y, to.x - from.x));
		launchFlungObject(obj, to);
		if (!first)
			first = obj;
	}
	return first;
}

//-------------------------------------------------------------------------------------------------
/// (714970, 75D740, E2) the place the shot went to is the one it throws round
Object *RA3FlingObjectNugget::createForShotAt(const Object *shooter, const Coord3D &from, const Coord3D &place, Real angle) const
{
	return ra3FlingThrowerOn() ? create(shooter, &place, nullptr, angle) : create(shooter, &from, &place, angle);
}

//-------------------------------------------------------------------------------------------------
// Retail 0x007799B0 -> 0x0075D740:
Object *RA3FlingObjectNugget::createRetail(const ThingTemplate *tt, Team *team, const Object *primaryObj, const Coord3D &center) const
{
	Object *first = nullptr;
	for (Int i = 0; i < m_count; ++i)
	{
		const Real d = GameLogicRandomValueReal(m_distanceMin, m_distanceMax);
		const Real a = GameLogicRandomValueReal(m_angleMin * (PI / 180.0f), m_angleMax * (PI / 180.0f));
		Coord3D from;
		from.x = center.x + DETMATH_cosf(a) * d + m_offset.x;
		from.y = center.y + DETMATH_sinf(a) * d + m_offset.y;
		from.z = center.z + m_offset.z;
		if (m_usePrimaryForOffsets && primaryObj != nullptr)
		{
			const Coord3D &p = *primaryObj->getPosition();
			const Real dx = p.x - center.x, dy = p.y - center.y, dz = p.z - center.z;
			const Real len2 = dx * dx + dz * dz + dy * dy;
			const Real k = sqrtf(len2) * 0.25f;
			const Real inv = len2 != 0.0f ? 1.0f / sqrtf(len2) : 0.0f;
			from.x += dx * inv * k;
			from.y += dy * inv * k;
		}
		Object *obj = TheThingFactory->newObject(tt, team);
		if (!obj)
			continue;
		Coord3D to = center;
		if (m_hasLandDistance)
		{
			const Real la = m_usePrimaryForOffsets ? a : GameLogicRandomValueReal(0.0f, 360.0f);
			const Real ld = GameLogicRandomValueReal(m_landMin, m_landMax);
			to.x += DETMATH_cosf(la) * ld;
			to.y += DETMATH_sinf(la) * ld;
		}
		const Bool thrower = ra3FlingThrowerOn();
		if (!thrower)
			obj->setProducer(primaryObj);
		obj->setPosition(&from);		// (it does not know who threw it)
		if (!thrower || RA3ProjectileUpdate::of(obj) != nullptr)
			obj->setOrientation(DETMATH_atan2f(to.y - from.y, to.x - from.x));
		// (75D740's end, 757840; E1) without a ProjectileUpdate it is not turned, and thrown at once, InitialDelay or not, as high as Height says; whether it dies as it
		// lands is its own physics' KillWhenRestingOnGround
		RA3PhysicsBehavior *physics = thrower && RA3ProjectileUpdate::of(obj) == nullptr ? RA3PhysicsBehavior::of(obj) : nullptr;
		if (physics != nullptr)
			physics->ra3LaunchCurve(to, m_height, m_speed, nullptr, nullptr);
		else
			launchFlungObject(obj, to);
		if (!first)
			first = obj;
	}
	return first;
}

//-------------------------------------------------------------------------------------------------
void RA3FlingObjectNugget::parse(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	static const FieldParse kFieldParse[] =
	{
		{ "ObjectName",              INI::parseAsciiString,         nullptr, offsetof(RA3FlingObjectNugget, m_objectName) },
		{ "Count",                   INI::parseInt,                 nullptr, offsetof(RA3FlingObjectNugget, m_count) },
		{ "Offset",                  INI::parseCoord3D,             nullptr, offsetof(RA3FlingObjectNugget, m_offset) },
		{ "DistanceMin",             INI::parseReal,                nullptr, offsetof(RA3FlingObjectNugget, m_distanceMin) },
		{ "DistanceMax",             INI::parseReal,                nullptr, offsetof(RA3FlingObjectNugget, m_distanceMax) },
		{ "AngleMin",                INI::parseReal,                nullptr, offsetof(RA3FlingObjectNugget, m_angleMin) },
		{ "AngleMax",                INI::parseReal,                nullptr, offsetof(RA3FlingObjectNugget, m_angleMax) },
		{ "LandMin",                 INI::parseReal,                nullptr, offsetof(RA3FlingObjectNugget, m_landMin) },
		{ "LandMax",                 INI::parseReal,                nullptr, offsetof(RA3FlingObjectNugget, m_landMax) },
		{ "Speed",                   INI::parseReal,                nullptr, offsetof(RA3FlingObjectNugget, m_speed) },
		{ "Height",                  INI::parseReal,                nullptr, offsetof(RA3FlingObjectNugget, m_height) },
		{ "InitialDelay",            INI::parseDurationUnsignedInt, nullptr, offsetof(RA3FlingObjectNugget, m_initialDelay) },
		{ "RA3UsePrimaryForOffsets", INI::parseBool,                nullptr, offsetof(RA3FlingObjectNugget, m_usePrimaryForOffsets) },
		{ "UsePrimaryObjectForOffsets", INI::parseBool,             nullptr, offsetof(RA3FlingObjectNugget, m_usePrimaryForOffsets) },
		{ "RA3HasLandDistance",      INI::parseBool,                nullptr, offsetof(RA3FlingObjectNugget, m_hasLandDistance) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	RA3FlingObjectNugget *nugget = new RA3FlingObjectNugget();
	ini->initFromINI(nugget, kFieldParse);
	static_cast<RA3ObjectCreationList *>(instance)->addNugget(nugget);
}

//-------------------------------------------------------------------------------------------------
void RA3FlingObjectNugget::bindFromSageBinary(const Sage::BinaryOCLFlingNugget &fn)
{
	m_objectName.set(fn.objectName.c_str());
	m_count = fn.count;
	if (fn.hasOffset)
	{
		m_offset.x = SageBinaryBinder::iniQuantizeNum(fn.offsetX);
		m_offset.y = SageBinaryBinder::iniQuantizeNum(fn.offsetY);
		m_offset.z = SageBinaryBinder::iniQuantizeNum(fn.offsetZ);
	}
	m_distanceMin = SageBinaryBinder::iniQuantizeNum(fn.distanceMin);
	m_distanceMax = SageBinaryBinder::iniQuantizeNum(fn.distanceMax);
	m_angleMin = SageBinaryBinder::iniQuantizeNum(fn.angleMin);
	m_angleMax = SageBinaryBinder::iniQuantizeNum(fn.angleMax);
	if (fn.hasLandDistance)
	{
		m_landMin = SageBinaryBinder::iniQuantizeNum(fn.landMin);
		m_landMax = SageBinaryBinder::iniQuantizeNum(fn.landMax);
		m_hasLandDistance = TRUE;
	}
	if (fn.ra3UsePrimaryForOffsets)
		m_usePrimaryForOffsets = TRUE;
	m_speed = SageBinaryBinder::iniQuantizeNum(fn.speed);
	if (fn.height != 0.0f)
		m_height = SageBinaryBinder::iniQuantizeNum(fn.height);
	if (fn.hasInitialDelay)
		m_initialDelay = SageBinaryBinder::msToFramesDuration(fn.initialDelayMs);
}
