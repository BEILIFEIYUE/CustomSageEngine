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
#include "GameLogic/Module/PhysicsUpdate.h"	// (round 24 C 24.6.3: the crusher's speed)
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"	// (round 26 C 8 (c): the crush weapon)
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Damage.h"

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
// (round 24 C 24.6.2) the ally rule applies: rules 4's push part on the crusher, not GGC_RA3_CRUSH_ALLY_OLD=1
static Bool ra3AllyRuleOn(const Object *crusher)
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_CRUSH_ALLY_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_CRUSH_ALLY_OLD")[0] == '1';
	return !old && crusher != nullptr && OpenCNCRules::physicsPart(OpenCNCRules::PHYS_PUSH, crusher);
}

//-------------------------------------------------------------------------------------------------
// (round 26 C 8 (c) c1', E1: 713950, gl26.c 12205-12235) a weapon's direct victim filter. Not mapped (stand-ins: never):
// PROJECTILES, SAME_HEIGHT_ONLY (not in our mask), the three victim kindof exceptions. (r28 B 8.10, E1 + E2; the user
// 11-11) item 4's IGNORE_WALL_RELATIONSHIP (the weapon's Flags, +172 & 0x400) with a wall victim (template +208 0x1000000 /
// 0x2000000: WALL_PIECE / WALL_HUB): through whatever the relationship (SovietCrushWeapon: an allied wall piece crushed,
// 999999 CRUSH). Its callers are rules 4's (ra3CrushKill's gate). GGC_RA3_CRUSH_ALLYWALL_OLD=1: not, as before (the
// ally's wall filtered out by the relationship bits: it stays)
static Bool ra3AllyWallOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_CRUSH_ALLYWALL_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_CRUSH_ALLYWALL_OLD")[0] == '1';
	return old;
}

static Bool ra3WeaponAffectsVictim(const WeaponTemplate *w, const Object *crusher, const Object *victim)
{
	const Int m = w->getAffectsMask();
	if (crusher == victim)
		return (m & WEAPON_AFFECTS_SELF) != 0;
	const Relationship rel = crusher->getRelationship(victim);
	if ((m & WEAPON_DOESNT_AFFECT_SIMILAR) && rel == ALLIES && crusher->getTemplate()->isEquivalentTo(victim->getTemplate()))
		return FALSE;
	if ((m & WEAPON_DOESNT_AFFECT_AIRBORNE) && victim->isSignificantlyAboveTerrain())
		return FALSE;
	if (w->isRA3IgnoreWallRelationship() && !ra3AllyWallOld()
			&& (victim->getTemplate()->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_WALL_PIECE)
				|| victim->getTemplate()->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_WALL_HUB)))
		return TRUE;
	return (m & (rel == ALLIES ? WEAPON_AFFECTS_ALLIES : rel == NEUTRAL ? WEAPON_AFFECTS_NEUTRALS : WEAPON_AFFECTS_ENEMIES)) != 0;
}

Bool ra3CrushKill(Object *crusher, ObjectID crusherId, Object *victim, Bool atOnce)
{
	if (victim == nullptr || victim->isEffectivelyDead())
		return TRUE;
	// the gate: rules 4's push part (the crusher's, or with it gone the victim's)
	const Object *gateObj = crusher != nullptr ? crusher : victim;
	if (!OpenCNCRules::physicsPart(OpenCNCRules::PHYS_PUSH, gateObj))
		return FALSE;
	const Bool weaponOld = GGC_LOGIC_ENV("GGC_RA3_CRUSH_WEAPON_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_CRUSH_WEAPON_OLD")[0] == '1';
	const Bool maxOld = GGC_LOGIC_ENV("GGC_RA3_CRUSH_MAXHEALTH_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_CRUSH_MAXHEALTH_OLD")[0] == '1';
	const WeaponTemplate *w = crusher != nullptr ? crusher->getTemplate()->getRA3CrushWeapon() : nullptr;
	const Bool prop = victim->getTemplate()->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_SIMPLE_OBJECT_PROP);
	const Bool horde = crusher != nullptr && crusher->getTemplate()->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_HORDE);
	// (diagnosis, reads only) GGC_RA3_CRUSH_LOG=1: each kill's way
	if (getenv("GGC_RA3_CRUSH_LOG") != nullptr)
		fprintf(stderr, "[crushkill] f%u %s %u -> %s %u: %s, weapon %s%s\n", TheGameLogic->getFrame(),
			crusher != nullptr ? crusher->getTemplate()->getName().str() : "(gone)", (unsigned)crusherId,
			victim->getTemplate()->getName().str(), (unsigned)victim->getID(), atOnce ? "at once" : "delayed",
			w != nullptr ? w->getName().str() : "none",
			w != nullptr && crusher != nullptr && !prop ? (ra3WeaponAffectsVictim(w, crusher, victim) ? " (affects)" : " (filtered out)") : "");
	if (!weaponOld && w != nullptr && crusher != nullptr && !crusher->isEffectivelyDead() && !prop && !(atOnce && horde))
	{
		if (ra3WeaponAffectsVictim(w, crusher, victim))
			TheWeaponStore->createAndFireTempWeapon(w, crusher, victim);
		return TRUE;
	}
	BodyModuleInterface *body = victim->getBodyModule();
	DamageInfo damageInfo;
	damageInfo.in.m_damageType = DAMAGE_CRUSH;
	damageInfo.in.m_deathType = DEATH_CRUSHED;
	damageInfo.in.m_sourceID = crusherId;
	damageInfo.in.m_amount = maxOld ? HUGE_DAMAGE_AMOUNT : (body != nullptr ? body->getMaxHealth() : 0.0f);
	victim->attemptDamage(&damageInfo);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Int ra3CrushRelation(const Object *crusher, const Object *victim)
{
	if (victim == nullptr || !ra3AllyRuleOn(crusher))
		return -1;
	static const Int s_rampage = RA3WeaponStatuses::statusIndex("RAMPAGING");
	static const Int s_flee = RA3WeaponStatuses::statusIndex("FLEE_OFF_MAP");
	if ((s_rampage >= 0 && RA3WeaponStatuses::isOn(crusher, s_rampage)) || (s_flee >= 0 && RA3WeaponStatuses::isOn(crusher, s_flee)))
		return 1;
	const ThingTemplate *ct = crusher->getTemplate(), *vt = victim->getTemplate();
	if (vt->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_CRUSHABLE_OBSTACLE) || ct->getRA3CrushAllies() || vt->getRA3AllowAllyCrush())
		return 1;
	if (crusher->getRelationship(victim) == ENEMIES)
		return 1;
	if (vt->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_CRUSHABLE_BUILDING))
		return 1;
	if (victim->isDisabledByType(DISABLED_UNMANNED) && victim->isKindOf(KINDOF_VEHICLE))
		return 1;
	return 0;
}

//-------------------------------------------------------------------------------------------------
static Bool ra3MayCrushRule(const Object *crusher, const Object *victim, Int rel)
{
	if (rel == 0)
		return FALSE;
	const UnsignedByte level = crusher->getCrusherLevel();
	if (level == 0 || level <= victim->getCrushableLevel())
		return FALSE;
	static const Int s_immobile = RA3WeaponStatuses::statusIndex("IMMOBILE");
	if (!crusher->getTemplate()->getRA3CrushWhileStationary() && s_immobile >= 0 && RA3WeaponStatuses::isOn(crusher, s_immobile))
		return FALSE;
	return TRUE;
}

Bool ra3MayCrush(const Object *crusher, const Object *victim, Bool generals)
{
	const Int rel = ra3CrushRelation(crusher, victim);
	if (rel < 0)
		return generals;
	const Bool may = ra3MayCrushRule(crusher, victim, rel);
	// (diagnosis, reads only) GGC_RA3_CRUSH_LOG=1: where the rule answers otherwise than Generals'
	static const Bool s_log = getenv("GGC_RA3_CRUSH_LOG") != nullptr && getenv("GGC_RA3_CRUSH_LOG")[0] == '1';
	if (s_log && may != generals)
		fprintf(stderr, "[crushrule] f%u %u %s -> %u %s: rel %d, generals %d, ours %d\n", TheGameLogic->getFrame(),
			(unsigned)crusher->getID(), crusher->getTemplate()->getName().str(), (unsigned)victim->getID(),
			victim->getTemplate()->getName().str(), rel, (int)generals, (int)may);
	return may;
}

//-------------------------------------------------------------------------------------------------
Bool ra3CrushesStationary(const Object *crusher)
{
	return ra3AllyRuleOn(crusher) && crusher->getTemplate()->getRA3CrushWhileStationary();
}

//-------------------------------------------------------------------------------------------------
Bool ra3CrushFastEnough(const Object *crusher)
{
	if (!ra3AllyRuleOn(crusher))
		return TRUE;
	const AIUpdateInterface *ai = crusher->getAI();
	const PhysicsBehavior *phys = crusher->getPhysics();
	if (ai == nullptr || ai->getCurLocomotor() == nullptr || phys == nullptr)
		return TRUE;
	const Real top = ai->getCurLocomotor()->getMaxSpeedForCondition(BODY_PRISTINE);
	return phys->getVelocityMagnitude() >= top * crusher->getTemplate()->getRA3MinCrushVelocity();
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
