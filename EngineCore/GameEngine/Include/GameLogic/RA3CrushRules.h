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

// RA3CrushRules.h -- how a Red Alert 3 crusher crushes: whom, at which contact, which end, with what (the original's SquishCollide
// 7A34E0 / 7A3AD0, CrushDie 6E99D0, ToppleUpdate 7BCC70). Asked by RA3PhysicsBehavior, RA3SquishCollide and RA3CrushDie; the rule
// that depends on rules 4's push part answers "not ours" (as Generals') without it.

#pragma once

#include "Lib/BaseType.h"
#include "Common/LogicSwitch.h"

class Object;

namespace RA3Crush
{

/// (P2, IDA round 11 sec. 11.11: 0x6E99D0, seven CPU cases) which part of the victim is crushed: one end already crushed,
/// the whole (TOTAL); else the nearest to where the crusher is of its middle (TOTAL), its back (BACK_END) and its front
/// (FRONT_END), not the one nearest the crusher's heading ray (Generals). CSE_RA3_CRUSHSEG_OLD=1: as Generals
inline Bool segmentByDistance()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_CRUSHSEG_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_CRUSHSEG_OLD")[0] == '1';
	return !old;
}

/// (rules 4, the physics' push part; IDA round 24 C 24.6.2, E1: 7A34E0's ally rule, 6FB8D0 0 enemy / 1 neutral / 2 ally)
/// -1: not ours (Generals' canCrushOrSquish: no allies, an UNMANNED crusher crushes nothing, neutrals crushed);
/// 1: the relationship lets crusher crush victim: the crusher RAMPAGING (60) or FLEE_OFF_MAP (54), the victim
/// CRUSHABLE_OBSTACLE, the crusher's CrushAllies, the victim's AllowAllyCrush (any of these: no relationship asked); else
/// an enemy, or the victim CRUSHABLE_BUILDING, or an UNMANNED VEHICLE victim; 0: refused (a neutral, an ally). One
/// that charges (7A3749: Object+0xB0 bit 21, the look CHARGING; 81BE80 / 80D2D0 set and clear it) crushes whatever is there. CrushAllies: the template's +784 (round 26 B 26.3.1, E1: 7EC920). CSE_RA3_CRUSH_ALLY_OLD=1: -1 always
Int relation(const Object *crusher, const Object *victim);
/// (6FB430: its template's +779) CrushEqualLevelProps as the crusher is now
Bool crushesEqualLevelProps(const Object *crusher);
/// (716770, E2: its template's +778 on, Object+176 bit 21, the look CHARGING, off) with CrushOnlyWhileCharging it runs over nothing now
Bool waitsForItsCharge(const Object *crusher);
/// (24.6.2) the physics' crush test with the ally rule: generals (canCrushOrSquish's answer) when relation is
/// -1; else the relationship as above, the crusher's level above the victim's, and the crusher not IMMOBILE (51) unless
/// it has CrushWhileStationary
Bool mayCrush(const Object *crusher, const Object *victim, Bool generals);
/// (7A34E0, 716770, 78E220, E1) by their statuses crusher does not crush victim: a CLONED crusher (76) nothing, an ATTACHED victim
/// (102) by nobody, a grappler (GRAPPLE_UPDATE_ACTIVE, 189) not the one on its own hook (IS_BEING_DRAGGED, 170; anyone else it does,
/// and others may crush the dragged one). One being dragged crushes like any other, by its locomotor's speed (6DDA50): 7A34E0 does not ask
/// that status of the crusher (E2). CSE_RA3_CRUSH_DRAGGED_OLD=1: it crushes nothing
Bool statusForbids(const Object *crusher, const Object *victim);
/// (7A34E0, 7BCC70, E1) a contact crushes only what has a SquishCollide or a ToppleUpdate: not a time bomb, a heap of ore or a drone, whatever their
/// CrushableLevel. (Uprising: always, as its own is not read.) CSE_RA3_SQUISH_NEEDED_OLD=1: always
Bool takesCrushing(const Object *victim);
/// (24.6.2) a crusher with CrushWhileStationary crushes standing (7A34E0's "on the move" test passes); only with the rule
Bool crushesStationary(const Object *crusher);
/// (24.6.3, E1: 78E220) the kill at once needs the crusher's speed at least its top speed x MinCrushVelocityPercent (else
/// it only slows: 79E630, not done); TRUE when the rule does not apply
Bool fastEnough(const Object *crusher);
/// (rules 4, round 25 C c1 with round 26 C section 8 (c) c1' / c1''; E1: 7A3AD0, 7A34E0 LABEL_67, 713950, 79EA50) a crush's
/// kill of victim by crusher (crusherId: the crusher, which may be gone): with the crusher there and alive and its
/// CrushWeapon (not for a SIMPLE_OBJECT_PROP victim; at once: not a HORDE crusher) the weapon is fired at the victim when
/// 713950's direct-victim filter lets it (its RadiusDamageAffects by the crusher's relationship to the victim, SELF,
/// NOT_SIMILAR, NOT_AIRBORNE; SovietCrushWeapon: ENEMIES NEUTRALS, so an ally let through by the ally rule takes nothing),
/// else nothing; without it CRUSH / CRUSHED damage of the victim's max health (79EA50: Body vt+72; Inactive / Prop body 0).
/// FALSE: not under rules 4's push part (the caller does Generals' HUGE damage). CSE_RA3_CRUSH_WEAPON_OLD=1: no weapon;
/// CSE_RA3_CRUSH_MAXHEALTH_OLD=1: HUGE damage
Bool kill(Object *crusher, ObjectID crusherId, Object *victim, Bool atOnce);
/// CustomSageEngine (rules 4, E138 12-01, NBM-2 / R44C-3: 7A34E0 / 7A3AD0 / 79EA50, E1 + E2; claude_docs/dmgpkg1_1201.md) a vehicle-style crush
/// of a victim without physics (the crushable obstacles' and the parked cars' SquishCollide has UseVehicleStyleCrush), only where
/// RA3SquishCollide::ownsCrush is FALSE (else its own update kills, 7A3AD0): IMMOBILE now, kill(.., FALSE)
/// after killDelay (runPending, before all the objects' turns), when the
/// direction check passes (directionPasses: velocity, backwards). FALSE: not started (not under rules 4,
/// CSE_RA3_CRUSH_KILLFLAG_OLD=1 (nothing looked at then), the direction, started already, dead)
Bool startPending(Object *crusher, Object *victim, const Coord3D &velocity, Bool backwards);
/// CustomSageEngine (GameObject XSD CrusherInfo, 0x007E1650): reduces the crusher's speed by the victim's CrushDecelerationPercent
/// (or matching ExtraCrushKillDelays deceleratePct) on crush impact (gated behind CSE_RA3_GAMEOBJECT_XSD_OLD / CSE_RAU_COMPAT_OLD)
void applyDeceleration(Object *crusher, const Object *victim);
/// (77B610 with 6DFEB0, by 7A34E0 as the crush starts; 76D410 from the victim's SquishCollide as it dies or goes: 77E6F0, 77E7B0) the
/// victim a crusher rides over meanwhile: its radius, its height and where it is. For the crusher's pose only: not saved
void addBump(const Object *crusher, const Object *victim);
/// (77E7B0) nobody rides over it any more
void dropBumps(const Object *victim);
/// (75A5D0 -> 713B70, E1) the crusher's weapon has CRUSH_VEHICLE (SovietCrushWeapon alone), and one of its nuggets does not take that one: of its two one
/// never does, the one that needs the protocol or the one it forbids
Bool weaponLetsGo(const Object *crusher, const Object *victim);
/// (6EF990) how much higher the ground is there for the crusher: within a victim's radius its height times the way from its middle
Real bumpAt(const Object *crusher, const Coord3D &point);
/// (template +748: CrushDecelerationPercent, a fraction of its top speed) what a crusher loses by a crush (78DE40)
Real decelerationOf(const Object *crusher);
/// (RA3GameLogic::beforeUpdates, each logic frame) the kept crushes whose time has come
void runPending();
/// (7661F0: the flag, the frame and the crusher, saved by the victim's SquishCollide) the kept crush of that victim, and one put back
Bool pendingOf(ObjectID victim, UnsignedInt &frame, ObjectID &crusher);
void putPending(ObjectID victim, UnsignedInt frame, ObjectID crusher);
/// (RA3GameLogic::reset) none kept
void resetPending();

/// whether a crusher has passed a crush point: it is past it (dot < 0) and not too far from it, or its way this frame (velocity)
/// went past the point that near it (R11.5 (6): 15 frames a second: it may never be in the small window round the point). dir: the
/// crusher's facing; dot: the point's distance ahead along it
Bool pointPassed(Real dot, Real distanceSquared, Real distanceTooFarSquared,
	const Coord3D& dir, const Coord3D& point, const Coord3D& crusherPos, const Coord3D& velocity);

/// (rules 4; IDA round 23 reader C, 23.6.5: SquishCollide's onCollide 7A34E0, CrushDie's onDie 7520C0 -> 6E99D0, E1 + E2)
/// Red Alert 3 crushes on contact: the first collision with a victim it may crush whose centre is not behind the crusher
/// (UseDirectionCheck, its default true; the data sets it false only for the parked cars and crushable obstacles:
/// imported 2026-11-08, directionPasses) kills the victim at once; there is no "passed the crush point". Which end:
/// CrushDie, the nearest of its middle, front and back to where the crusher is at that moment (no half step back). With
/// the physics' push part (the collision responses: physicsPart(PHYS_PUSH)); not a vehicle crushing a vehicle (the
/// original's vehicle-style crush, vehicleStyleCrush; with the data (2026-11-08) also a victim with physics whose
/// SquishCollide has UseVehicleStyleCrush). CSE_RA3_CRUSH_CONTACT_OLD=1: Generals' passed-point test and CrushDie's half step
Bool crushesOnContact(const Object *crusher, const Object *victim);

/// (rules 4, the vehicle-style crush; 23.6.5: 7A34E0's branch when the victim's SquishCollide has UseVehicleStyleCrush or
/// the victim is a VEHICLE, and the crusher is a VEHICLE; sh23.c E1, asm E2) at the contact (the direction check passing)
/// the victim gets IMMOBILE (status 51) and is killed after its CrushKillDelay (Wake_addFrame); with the crusher's
/// NO_SQUISHCOLLIDE_DELAY (status 70) after 1 frame. Ours: a VEHICLE crusher, with the physics' push part, on a VEHICLE or
/// (2026-11-08, the data imported: ThingTemplate::getRA3VehicleStyleCrush) a victim whose SquishCollide has
/// UseVehicleStyleCrush and that has physics (the kill's timer is its physics': ra3StartVehicleCrush; the original's is
/// in the SquishCollide. The parked cars and crushable obstacles have none: those as before, at once: DEFERRED);
/// CSE_RA3_VEHICLE_CRUSH_OLD=1: none (the passed-point test, as before); CSE_RA3_SQUISH_DATA_OLD=1: VEHICLE victims only
Bool vehicleStyleCrush(const Object *crusher, const Object *victim);
/// (vehicle-style crush) the frames to the kill: the crusher's NO_SQUISHCOLLIDE_DELAY: 1; else the victim's CrushKillDelay
/// (its SquishCollide's, imported 2026-11-08: ThingTemplate::getRA3CrushKillDelayMs; one without SquishCollide, or
/// CSE_RA3_SQUISH_DATA_OLD=1: BaseVehicle's 1.5 s), truncated (round 24 C 24.6.3, E1: 4D45D0
/// Scale_orCeil(GameLogic, seconds, 0), its third argument 0: (int)(frames a second x seconds); 1.5 s = 22 frames),
/// at least 1. CSE_RA3_CRUSH_TRUNC_OLD=1: rounded up (23), as before
UnsignedInt killDelay(const Object *crusher, const Object *victim);

/// (23.6.5, 7A3651-7A371A, E2) the direction check: the victim's centre is not behind the crusher along its facing
/// (reversed when it moves backwards: Loc+64 & 0x80; ours: backwards = its forward speed < 0) from where it is, or from its
/// second position (6FD200: what 6E0030 saved of its place, +488: RA3ObjectExtension::poseSaved; here its place less velocity). A victim whose SquishCollide has UseDirectionCheck false (the parked cars, the crushable
/// obstacles; imported 2026-11-08): always (7A34E0: +16 zero skips the check); CSE_RA3_SQUISH_DATA_OLD=1: checked for all
Bool directionPasses(const Object *crusher, const Object *victim, const Coord3D& velocity, Bool backwards);

}
