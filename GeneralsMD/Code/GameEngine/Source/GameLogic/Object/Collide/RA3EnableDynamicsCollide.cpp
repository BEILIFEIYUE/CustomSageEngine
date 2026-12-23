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

#include "GameLogic/Module/RA3EnableDynamicsCollide.h"
#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include <algorithm>
#include <cmath>

void RA3EnableDynamicsCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weight", INI::parseReal, nullptr, offsetof(RA3EnableDynamicsCollideModuleData, m_weight) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3EnableDynamicsCollide::RA3EnableDynamicsCollide(Thing *thing, const ModuleData *moduleData)
	: CollideModule(thing, moduleData)
{
}

RA3EnableDynamicsCollide::~RA3EnableDynamicsCollide() {}

void RA3EnableDynamicsCollide::onCollide(Object *other, const Coord3D *, const Coord3D *)
{
	Object *obj = getObject();
	if (!obj || obj->isEffectivelyDead())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_lastImpactFrame == now)
		return;

	RA3PhysicsBehavior *phys = RA3PhysicsBehavior::of(obj);
	const Bool isFlung = RA3WeaponStatuses::isOn(obj, "FLUNG_INTO_AIR") || (phys && phys->ra3InFlight());

	// EnableDynamicsCollide (0x007900A0): simulated prop knocked away when hit by a moving vehicle/unit
	if (!isFlung && other && !other->isKindOf(KINDOF_IMMOBILE) && !other->isKindOf(KINDOF_INFANTRY))
	{
		m_lastImpactFrame = now;
		if (phys)
		{
			const Real dx = obj->getPosition()->x - other->getPosition()->x;
			const Real dy = obj->getPosition()->y - other->getPosition()->y;
			const Real len = std::max(1.0f, sqrtf(dx * dx + dy * dy));
			Coord3D vel;
			vel.x = (dx / len) * 3.0f;
			vel.y = (dy / len) * 3.0f;
			vel.z = 2.0f;
			RA3WeaponStatuses::set(obj, "FLUNG_INTO_AIR", TRUE);
			phys->ra3LaunchWithVelocity(vel, other, nullptr, TRUE);
		}
	}
	else if (isFlung && other == nullptr)
	{
		m_lastImpactFrame = now;
		RA3WeaponStatuses::set(obj, "FLUNG_INTO_AIR", FALSE);
	}
}

void RA3EnableDynamicsCollide::crc(Xfer *xfer) { CollideModule::crc(xfer); }
void RA3EnableDynamicsCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CollideModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_lastImpactFrame);
}
void RA3EnableDynamicsCollide::loadPostProcess() { CollideModule::loadPostProcess(); }
