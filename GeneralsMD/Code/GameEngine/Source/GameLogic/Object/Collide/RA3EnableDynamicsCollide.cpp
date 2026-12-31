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
#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3CrushRules.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "WWMath/DetMath.h"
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

/** 77E4C0 (E1): what may run over it (its CrusherLevel over this one's CrushableLevel, or as high with CrushEqualLevelProps) knocks it off: it looks
	* EXPLODED_BOUNCING, touches nothing any more (998670), and shakes that one by Weight of its part of its top speed (51AEB0). Not here: its model
	* flies off by itself then, which is the drawing's alone (its draw module's rigid body: ours stays where it is). CSE_RA3_DYNAMICS_COLLIDE_OLD=1: thrown
	* by a push of our own, those with a physics module (in the data none) */
void RA3EnableDynamicsCollide::knockOff(Object *other)
{
	Object *obj = getObject();
	const Int level = other->getCrusherLevel(), its = obj->getCrushableLevel();
	if (level < its || (level == its && !RA3Crush::crushesEqualLevelProps(other)))
		return;
	static const Int s_bouncing = ModelConditionFlags::getSingleBitFromName("EXPLODED_BOUNCING");
	if (s_bouncing >= 0)
		obj->setModelConditionState((ModelConditionFlagType)s_bouncing);
	if (RA3PartitionManager::get() == nullptr || !RA3PartitionManager::get()->touchesNothing(obj))
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(other);
	const RA3Locomotor *locomotor = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	const RA3Mover *mover = ai != nullptr ? ai->getRA3Mover() : nullptr;
	Real top = locomotor != nullptr ? locomotor->ra3TopSpeedNow(other) : 0.0f;
	if (locomotor != nullptr && locomotor->getRA3SpeedCap() != -1.0f)
		top = std::min(top, locomotor->getRA3SpeedCap());
	const Coord3D &at = *obj->getPosition(), &from = *other->getPosition();
	if (top > 0.0f && mover != nullptr && other->getDrawable() != nullptr)
		RA3DrawableExtension::applyBounce(other->getDrawable(), mover->getLoco().speed / top * getRA3EnableDynamicsCollideModuleData()->m_weight,
			DETMATH_atan2f(at.y - from.y, at.x - from.x));
}

void RA3EnableDynamicsCollide::onCollide(Object *other, const Coord3D *, const Coord3D *)
{
	if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DYNAMICS_COLLIDE_OLD")))
	{
		if (other != nullptr)
			knockOff(other);
		return;
	}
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
