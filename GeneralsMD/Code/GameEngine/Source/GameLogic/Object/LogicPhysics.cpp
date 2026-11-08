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

// LogicPhysics.cpp -- OpenCNC: the rule-set-dependent parts of the logic physics (the four-line plan, P1; see the header)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/ThingTemplate.h"	// (the SquishCollide data)

#include "GameLogic/LogicPhysics.h"

#include "GameLogic/AI/Steering/SteeringSystem.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

namespace LogicPhysics
{

//-------------------------------------------------------------------------------------------------
Real floorHeight(Object *obj, Real x, Real y, Real oldZ)
{
	// do not allow object to pass through the ground
	Real groundZ = TheTerrainLogic->getLayerHeight(x, y, obj->getLayer());
	if( obj->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
	{
		groundZ += obj->getCarrierDeckHeight();
	}
	// OpenCNC (Red Alert 3): a ship's floor is the sea (the submarines' under its surface); a sunk one goes down.
	// Below that height (a submarine coming up, at its locomotor's pace), the floor is where it is
	if (seaAndPadFloors(obj) && obj->getLayer() == LAYER_GROUND && !obj->isEffectivelyDead())
	{
		const AIUpdateInterface *ai = obj->getAI();
		const Locomotor *loco = ai ? ai->getCurLocomotor() : nullptr;
		Real seaZ;
		if (loco && loco->getSeaLevelZ(x, y, &seaZ) && seaZ > groundZ)
			groundZ = min(seaZ, max(oldZ, groundZ));
		// (R7.8 (2)) a building floating on the sea (RA3Buildability::settleOnWater) stays on it
		else if (!loco && obj->isKindOf(KINDOF_STRUCTURE) && RA3WeaponStatuses::isOn(obj, "OVER_WATER") &&
		         TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > groundZ)
			groundZ = seaZ;
		// (V3 of the comparison with the original) an aircraft down at its airfield stands on its pad: the pad's bone
		// (Runway<c>Park<r>Han, 5 over the airfield's floor). It fell to the ground under it -- on a floating airfield
		// the sea's floor, under the water: the parked aircraft were not seen, a landing one sank out of sight, one
		// taking off came up through the water 10-19 frames late (the original's test2). GGC_RA3_PAD_OLD=1: as before
		const Bool padOld = GGC_LOGIC_ENV("GGC_RA3_PAD_OLD") && GGC_LOGIC_ENV("GGC_RA3_PAD_OLD")[0] == '1';
		if (!padOld && ai && obj->isKindOf(KINDOF_AIRCRAFT) && ai->getCurLocomotorSetType() == LOCOMOTORSET_TAXIING)
			if (Object *producer = TheGameLogic->findObjectByID(obj->getProducerID()))
				for (BehaviorModule **m = producer->getBehaviorModules(); *m; ++m)
					if (ParkingPlaceBehaviorInterface *pp = (*m)->getParkingPlaceBehaviorInterface())
					{
						if (pp->hasReservedSpace(obj->getID()))
						{
							ParkingPlaceBehaviorInterface::PPInfo info;
							pp->calcPPInfo(obj->getID(), &info);
							const Real dx = info.parkingSpace.x - x, dy = info.parkingSpace.y - y;
							if (dx * dx + dy * dy < 30.0f * 30.0f && info.parkingSpace.z > groundZ)
								groundZ = info.parkingSpace.z;
						}
						break;
					}
	}
	return groundZ;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (R11.5 (6)): Red Alert 3's logic runs at 15 frames a second and a crusher goes twice as far in a frame: it
	may step over the small window round the point (an infantryman's: about 4.5 across) without ever being in it; it has
	passed the point when it was not past it before this frame's move (its velocity) and its way went that near it.
	(Moved from PhysicsUpdate.cpp unchanged.) */
//-------------------------------------------------------------------------------------------------
Bool crushPointPassed(const Object *crusher, Real dot, Real distanceSquared, Real distanceTooFarSquared,
	const Coord3D& dir, const Coord3D& point, const Coord3D& crusherPos, const Coord3D& velocity)
{
	if ((dot < 0) && (distanceSquared < distanceTooFarSquared))
		return TRUE;
	if (!LogicPhysics::sweptCrushPoints(crusher) || dot >= 0)
		return FALSE;
	const Real dotBefore = dir.x * (point.x - (crusherPos.x - velocity.x)) + dir.y * (point.y - (crusherPos.y - velocity.y));
	if (dotBefore < 0)
		return FALSE;
	const Real perpSquared = distanceSquared - dot * dot;
	return perpSquared < distanceTooFarSquared;
}

//-------------------------------------------------------------------------------------------------
// (2026-11-08) GGC_RA3_SQUISH_DATA_OLD=1: the SquishCollide data not used (the stand-ins: 1.5 s, VEHICLE victims only for
// the vehicle-style crush, the direction check for all)
static Bool squishDataOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_SQUISH_DATA_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_SQUISH_DATA_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
// (7A34E0's branch: the victim a VEHICLE or its SquishCollide's UseVehicleStyleCrush) a victim for the vehicle-style crush;
// one by the flag only with physics (ours keeps the kill's timer there: PhysicsBehavior::ra3StartVehicleCrush)
static Bool vehicleStyleVictim(const Object *victim)
{
	if (victim->isKindOf(KINDOF_VEHICLE))
		return TRUE;
	return !squishDataOld() && victim->getTemplate()->getRA3VehicleStyleCrush() && victim->getPhysics() != nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool crushesOnContact(const Object *crusher, const Object *victim)
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_CRUSH_CONTACT_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_CRUSH_CONTACT_OLD")[0] == '1';
	if (old || crusher == nullptr || victim == nullptr || !OpenCNCRules::physicsPart(OpenCNCRules::PHYS_PUSH, crusher))
		return FALSE;
	// (the original's vehicle-style crush, 7A34E0: not done; these keep the passed-point test)
	return !(crusher->isKindOf(KINDOF_VEHICLE) && vehicleStyleVictim(victim));
}

//-------------------------------------------------------------------------------------------------
Bool vehicleStyleCrush(const Object *crusher, const Object *victim)
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_VEHICLE_CRUSH_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_VEHICLE_CRUSH_OLD")[0] == '1';
	if (old || crusher == nullptr || victim == nullptr || !OpenCNCRules::physicsPart(OpenCNCRules::PHYS_PUSH, crusher))
		return FALSE;
	// (crushesOnContact's own switch too: GGC_RA3_CRUSH_CONTACT_OLD=1 is the whole crush as before)
	const Bool contactOld = GGC_LOGIC_ENV("GGC_RA3_CRUSH_CONTACT_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_CRUSH_CONTACT_OLD")[0] == '1';
	return !contactOld && crusher->isKindOf(KINDOF_VEHICLE) && vehicleStyleVictim(victim);
}

//-------------------------------------------------------------------------------------------------
UnsignedInt vehicleCrushKillDelay(const Object *crusher, const Object *victim)
{
	if (crusher != nullptr && RA3WeaponStatuses::isOn(crusher, "NO_SQUISHCOLLIDE_DELAY"))
		return 1;
	// (2026-11-08) the victim's CrushKillDelay (its SquishCollide's); none: BaseVehicle's 1.5 s, the stand-in
	const Int ms = victim != nullptr && !squishDataOld() ? victim->getTemplate()->getRA3CrushKillDelayMs() : -1;
	// (round 24 C 24.6.3, E1: 4D45D0 truncates: frames a second x seconds, to an int; 1.5 s = 22.5 -> 22)
	const Bool truncOld = GGC_LOGIC_ENV("GGC_RA3_CRUSH_TRUNC_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_CRUSH_TRUNC_OLD")[0] == '1';
	if (!truncOld)
	{
		const Real seconds = ms >= 0 ? (Real)ms / 1000.0f : 1.5f;
		const UnsignedInt cut = (UnsignedInt)((Real)LOGICFRAMES_PER_SECOND * seconds);
		return cut > 0 ? cut : 1;
	}
	const UnsignedInt frames = ms >= 0 ? (UnsignedInt)ceilf((Real)ms * LOGICFRAMES_PER_MSEC_REAL)
		: (UnsignedInt)ceilf(1.5f * (Real)LOGICFRAMES_PER_SECOND);
	return frames > 0 ? frames : 1;
}

//-------------------------------------------------------------------------------------------------
Bool crushDirectionPasses(const Object *crusher, const Object *victim, const Coord3D& velocity, Bool backwards)
{
	// (2026-11-08) the victim's SquishCollide without UseDirectionCheck (the parked cars, the crushable obstacles): any way
	if (!squishDataOld() && !victim->getTemplate()->getRA3CrushDirectionCheck())
		return TRUE;
	Coord3D dir = *crusher->getUnitDirectionVector2D();
	if (backwards)
	{
		dir.x = -dir.x;
		dir.y = -dir.y;
	}
	const Coord3D *at = crusher->getPosition();
	const Coord3D *v = victim->getPosition();
	if ((v->x - at->x) * dir.x + (v->y - at->y) * dir.y >= 0.0f)
		return TRUE;
	return (v->x - (at->x - velocity.x)) * dir.x + (v->y - (at->y - velocity.y)) * dir.y >= 0.0f;
}

//-------------------------------------------------------------------------------------------------
Bool steeringReplacesPush(const Object *obj, Bool otherImmobile)
{
	return !otherImmobile && TheSteering != nullptr && TheSteering->isSteered(obj->getID());
}

}
