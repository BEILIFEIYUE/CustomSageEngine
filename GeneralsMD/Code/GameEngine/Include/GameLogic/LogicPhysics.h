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

// LogicPhysics.h -- OpenCNC: the rule-set-dependent parts of the logic physics in one place (the four-line plan, P1).
//
// The logic physics is Generals' (PhysicsBehavior, Locomotor, the crush collisions); the SAGE games (Red Alert 3 /
// Uprising, C&C 3 / Kane's Wrath, C&C 4) changed it in places. Those changes were tests of TheGlobalData->m_ra3Only
// spread over the physics code; they are asked here instead, one question per change, so that
//   - every way the SAGE physics differs from Generals' is listed in one file (with where it came from);
//   - the new logic physics (P2, OpenCNCRules::FEATURE_NEW_PHYSICS) and later per-game differences change one place;
//   - the rule set is the object's (OpenCNCRules::ruleSetOf), ready for games of several titles in one match.
// Each question has exactly the answer m_ra3Only gave: Generals' objects are as they were, bit for bit.
//
// The floor an object stands on (terrain layer, carrier deck, the sea, a floating building, an airfield's pad) is
// worked out here too (floorHeight), for PhysicsBehavior::update.
//
// Not here, because no rule-set test decides them: branches that only the SAGE games' data reaches (fields only the
// SAGE importers set; a Generals object never has them). In Locomotor: RA3CanReverseMove / RA3ReverseMoveSpeed (the
// reverse move order), RA3TurnSlowdown and RA3ClampToPathTangent (ra3TurnSpeed), RA3WaterTransitionFX (with
// waterCrossingFX), RA3WaterSurfaceOffset and RA3SmoothZ (submarines: SUBMERGED / SURFACED), RA3ActiveStatus /
// RA3ActiveModelConditions, and TakeOffAndLandingSpeed (with ownTakeOffAndLanding). In the logic generally: the
// RA3* / CC3* modules, which only SAGE objects have. When games of several titles share a match these follow the object's
// data, which is what they should do; a mod that gives a Generals object such a field gets the SAGE behaviour.

#pragma once

#include "Lib/BaseType.h"
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"

#include <stdlib.h>

class Object;

namespace LogicPhysics
{

/// does this object follow a SAGE game's physics (what was TheGlobalData->m_ra3Only); null: the game's
inline Bool sage(const Object *obj)
{
	return OpenCNCRules::ruleSetOf(obj) != OpenCNCRules::RULESET_GENERALS;
}

// ---- forces and integration (PhysicsBehavior)

/// (R11.5 (6)) a motive force from an earlier frame not integrated yet is replaced by a new one, not added to it
/// (asleep, a unit woken by its locomotor's force got it twice on its first frame)
inline Bool replacesPendingMotiveForce(const Object *obj) { return sage(obj); }

/// forward speed is the velocity's projection on the facing (Generals' retail measure understates it on the
/// diagonals: R5.13); null object: the game's
inline Bool forwardSpeedIsProjection(const Object *obj) { return sage(obj); }

/// what flies takes no falling damage (R11.5 (6): repair drones settling on a war factory died of it)
inline Bool flyersTakeNoFallingDamage(const Object *obj) { return sage(obj); }

/// thrown down and paralyzed, it lies there (MODELCONDITION_STUNNED) until it gets up (Object::checkDisabledStatus):
/// the stun relief does not clear the look, and it lies once it lands
inline Bool liesUntilStandUp(const Object *obj) { return sage(obj); }

/// (P2) Red Alert 3's ballistic flight: what is thrown (a shock wave, Yuriko's lift let go, the Magnetic Satellite, a
/// FlingObject) goes along a precomputed cubic Bezier, a sample a logic frame (PhysicsBehavior::ra3LaunchCurve; the spec
/// claude/P2弹道运动规格.md). Red Alert 3's objects only (C&C 3 and 4 not checked yet). GGC_RA3_BALLISTIC_OLD=1: as before
/// (straight FlingObjects, the satellite's steady lift, the 225 units/s^2 fall, the shock wave's integrated velocity)
inline Bool ballisticOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_BALLISTIC_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_BALLISTIC_OLD")[0] == '1';
	return old;
}
inline Bool ballisticFlight(const Object *obj)
{
	return OpenCNCRules::ruleSetOf(obj) == OpenCNCRules::RULESET_RA3 && !ballisticOld();
}

// ---- collisions (PhysicsBehavior::onCollide, the crush tests, SquishCollide)

/// an immobile object (a building with a Physics module) is not pushed by what bumps into it (a soldier leaving a
/// garrison)
inline Bool immobileIsNotPushed(const Object *obj) { return sage(obj); }

/// (R11.5 (6)) a crusher has also passed a crush point it stepped over within this frame's move (15 frames a second:
/// it may never be in the small window round the point)
inline Bool sweptCrushPoints(const Object *crusher) { return sage(crusher); }

/// (P2, IDA round 11 §11.11: 0x6E99D0, seven CPU cases) which part of the victim is crushed: one end already crushed,
/// the whole (TOTAL); else the nearest to where the crusher is of its middle (TOTAL), its back (BACK_END) and its front
/// (FRONT_END), not the one nearest the crusher's heading ray (Generals). GGC_RA3_CRUSHSEG_OLD=1: as Generals
inline Bool crushSegmentByDistance(const Object *crusher)
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_CRUSHSEG_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_CRUSHSEG_OLD")[0] == '1';
	return !old && sage(crusher);
}

/// (R5.12) the crusher plays its SoundCrushing as it crushes
inline Bool crusherPlaysCrushingSound(const Object *crusher) { return sage(crusher); }

/// (rules 4, the physics' push part; IDA round 24 C 24.6.2, E1: 7A34E0's ally rule, 6FB8D0 0 enemy / 1 neutral / 2 ally)
/// -1: not ours (Generals' canCrushOrSquish: no allies, an UNMANNED crusher crushes nothing, neutrals crushed);
/// 1: the relationship lets crusher crush victim: the crusher RAMPAGING (60) or FLEE_OFF_MAP (54), the victim
/// CRUSHABLE_OBSTACLE, the crusher's CrushAllies, the victim's AllowAllyCrush (any of these: no relationship asked); else
/// an enemy, or the victim CRUSHABLE_BUILDING, or an UNMANNED VEHICLE victim; 0: refused (a neutral, an ally). Not mapped:
/// the crusher's "charging" bit (Object+0xB0 bit 21; round 26 B 26.3.2: only AIChargeTargetState sets / clears it, 81BE80 /
/// 80D2D0, which we have not; Red Alert 3's data uses neither CHARGING nor CrushOnlyWhileCharging: a crusher here never
/// charges, a stand-in). CrushAllies: the template's +784 (round 26 B 26.3.1, E1: 7EC920). GGC_RA3_CRUSH_ALLY_OLD=1: -1 always
Int ra3CrushRelation(const Object *crusher, const Object *victim);
/// (24.6.2) the physics' crush test with the ally rule: generals (canCrushOrSquish's answer) when ra3CrushRelation is
/// -1; else the relationship as above, the crusher's level above the victim's, and the crusher not IMMOBILE (51) unless
/// it has CrushWhileStationary
Bool ra3MayCrush(const Object *crusher, const Object *victim, Bool generals);
/// (24.6.2) a crusher with CrushWhileStationary crushes standing (7A34E0's "on the move" test passes); only with the rule
Bool ra3CrushesStationary(const Object *crusher);
/// (24.6.3, E1: 78E220) the kill at once needs the crusher's speed at least its top speed x MinCrushVelocityPercent (else
/// it only slows: 79E630, not done); TRUE when the rule does not apply
Bool ra3CrushFastEnough(const Object *crusher);
/// (rules 4, round 25 C c1 with round 26 C section 8 (c) c1' / c1''; E1: 7A3AD0, 7A34E0 LABEL_67, 713950, 79EA50) a crush's
/// kill of victim by crusher (crusherId: the crusher, which may be gone): with the crusher there and alive and its
/// CrushWeapon (not for a SIMPLE_OBJECT_PROP victim; at once: not a HORDE crusher) the weapon is fired at the victim when
/// 713950's direct-victim filter lets it (its RadiusDamageAffects by the crusher's relationship to the victim, SELF,
/// NOT_SIMILAR, NOT_AIRBORNE; SovietCrushWeapon: ENEMIES NEUTRALS, so an ally let through by the ally rule takes nothing),
/// else nothing; without it CRUSH / CRUSHED damage of the victim's max health (79EA50: Body vt+72; Inactive / Prop body 0).
/// FALSE: not under rules 4's push part (the caller does Generals' HUGE damage). GGC_RA3_CRUSH_WEAPON_OLD=1: no weapon;
/// GGC_RA3_CRUSH_MAXHEALTH_OLD=1: HUGE damage
Bool ra3CrushKill(Object *crusher, ObjectID crusherId, Object *victim, Bool atOnce);
/// OpenCNC (rules 4, E138 12-01, NBM-2 / R44C-3: 7A34E0 / 7A3AD0 / 79EA50, E1 + E2; claude_docs/dmgpkg1_1201.md) a vehicle-style crush
/// of a victim without physics (the crushable obstacles' and the parked cars' SquishCollide has UseVehicleStyleCrush; the original
/// keeps the timer in the SquishCollide, ours in the victim's physics: ra3StartVehicleCrush): IMMOBILE now, ra3CrushKill(.., FALSE)
/// after vehicleCrushKillDelay (ra3RunPendingCrushes, each logic frame before the objects' updates: STAND-IN; not saved), when the
/// direction check passes (crushDirectionPasses: velocity, backwards). FALSE: not started (not under rules 4,
/// GGC_RA3_CRUSH_KILLFLAG_OLD=1 (nothing looked at then), the direction, started already, dead)
Bool ra3StartPendingCrush(Object *crusher, Object *victim, const Coord3D &velocity, Bool backwards);
/// OpenCNC (GameObject XSD CrusherInfo, 0x007E1650): reduces the crusher's speed by the victim's CrushDecelerationPercent
/// (or matching ExtraCrushKillDelays deceleratePct) on crush impact (gated behind GGC_RA3_GAMEOBJECT_XSD_OLD / GGC_RAU_COMPAT_OLD)
void ra3ApplyCrushDeceleration(Object *crusher, const Object *victim);
/// (GameLogic::update, each logic frame) the kept crushes whose time has come
void ra3RunPendingCrushes();
/// (GameLogic::reset) none kept
void ra3ResetPendingCrushes();

/// whether a crusher has passed a crush point: it is past it (dot < 0) and not too far from it; with sweptCrushPoints
/// also when its way this frame (velocity) went past the point that near it. dir: the crusher's facing; dot: the
/// point's distance ahead along it
Bool crushPointPassed(const Object *crusher, Real dot, Real distanceSquared, Real distanceTooFarSquared,
	const Coord3D& dir, const Coord3D& point, const Coord3D& crusherPos, const Coord3D& velocity);

/// (rules 4; IDA round 23 reader C, 23.6.5: SquishCollide's onCollide 7A34E0, CrushDie's onDie 7520C0 -> 6E99D0, E1 + E2)
/// Red Alert 3 crushes on contact: the first collision with a victim it may crush whose centre is not behind the crusher
/// (UseDirectionCheck, its default true; the data sets it false only for the parked cars and crushable obstacles:
/// imported 2026-11-08, crushDirectionPasses) kills the victim at once; there is no "passed the crush point". Which end:
/// CrushDie, the nearest of its middle, front and back to where the crusher is at that moment (no half step back). With
/// the physics' push part (the collision responses: physicsPart(PHYS_PUSH)); not a vehicle crushing a vehicle (the
/// original's vehicle-style crush, vehicleStyleCrush; with the data (2026-11-08) also a victim with physics whose
/// SquishCollide has UseVehicleStyleCrush). GGC_RA3_CRUSH_CONTACT_OLD=1: Generals' passed-point test and CrushDie's half step
Bool crushesOnContact(const Object *crusher, const Object *victim);

/// (rules 4, the vehicle-style crush; 23.6.5: 7A34E0's branch when the victim's SquishCollide has UseVehicleStyleCrush or
/// the victim is a VEHICLE, and the crusher is a VEHICLE; sh23.c E1, asm E2) at the contact (the direction check passing)
/// the victim gets IMMOBILE (status 51) and is killed after its CrushKillDelay (Wake_addFrame); with the crusher's
/// NO_SQUISHCOLLIDE_DELAY (status 70) after 1 frame. Ours: a VEHICLE crusher, with the physics' push part, on a VEHICLE or
/// (2026-11-08, the data imported: ThingTemplate::getRA3VehicleStyleCrush) a victim whose SquishCollide has
/// UseVehicleStyleCrush and that has physics (the kill's timer is its physics': ra3StartVehicleCrush; the original's is
/// in the SquishCollide. The parked cars and crushable obstacles have none: those as before, at once: DEFERRED);
/// GGC_RA3_VEHICLE_CRUSH_OLD=1: none (the passed-point test, as before); GGC_RA3_SQUISH_DATA_OLD=1: VEHICLE victims only
Bool vehicleStyleCrush(const Object *crusher, const Object *victim);
/// (vehicle-style crush) the frames to the kill: the crusher's NO_SQUISHCOLLIDE_DELAY: 1; else the victim's CrushKillDelay
/// (its SquishCollide's, imported 2026-11-08: ThingTemplate::getRA3CrushKillDelayMs; one without SquishCollide, or
/// GGC_RA3_SQUISH_DATA_OLD=1: BaseVehicle's 1.5 s, the stand-in before), truncated (round 24 C 24.6.3, E1: 4D45D0
/// Scale_orCeil(GameLogic, seconds, 0), its third argument 0: (int)(frames a second x seconds); 1.5 s = 22 frames),
/// at least 1. GGC_RA3_CRUSH_TRUNC_OLD=1: rounded up (23), as before
UnsignedInt vehicleCrushKillDelay(const Object *crusher, const Object *victim);

/// (23.6.5, 7A3651-7A371A, E2) the direction check: the victim's centre is not behind the crusher along its facing
/// (reversed when it moves backwards: Loc+64 & 0x80; ours: backwards = its forward speed < 0) from where it is, or from its
/// second position (6FD200, its drawn position, not exported; ours: where it was before this frame's move, its position
/// less its velocity: E0). A victim whose SquishCollide has UseDirectionCheck false (the parked cars, the crushable
/// obstacles; imported 2026-11-08): always (7A34E0: +16 zero skips the check); GGC_RA3_SQUISH_DATA_OLD=1: checked for all
Bool crushDirectionPasses(const Object *crusher, const Object *victim, const Coord3D& velocity, Bool backwards);

/// (the new pathfinding, PATH_STEERING) a unit the steering drives avoids other units through ORCA only, so the push
/// apart (PhysicsBehavior::pushApart) leaves it alone, except against immobile objects (the bounce off a building stays
/// as the last resort when the steering's obstacles lag). The plan's rule for stage 5: avoidance changes velocities
/// before integration, pushing resolves overlaps after it
Bool steeringReplacesPush(const Object *obj, Bool otherImmobile);

// ---- the floor (floorHeight)

/// a ship's floor is the sea (a submarine's under its surface), a floating building's the water's surface, a parked
/// aircraft's its pad (R7.8 (2), V3)
inline Bool seaAndPadFloors(const Object *obj) { return sage(obj); }

/// where this object's physics may stand at (x, y) this frame: its layer's height (with a carrier deck's offset) and, in
/// the SAGE games, the sea, a floating building's water or its airfield pad. oldZ: its height before this frame's move
/// (a submarine coming up keeps its floor where it is, below the sea's, rising at its locomotor's pace)
/// (rules 4, E210 12-08, SEA_Z744: Locomotor::ra3SeaStepOn) and a sea-level locomotor stepping as the original's 744630 keeps its floor
/// where it is above the sea's level too: the step changes z directly, without a velocity (no fall to the sea's level below)
Real floorHeight(Object *obj, Real x, Real y, Real oldZ);

// ---- locomotors (Locomotor; null object: the game's)

/// (R6.6) a fixed-wing locomotor in ultra-accurate mode goes straight up and down on its pad (no least speed)
inline Bool wingsGoVerticalOnPad(const Object *obj) { return sage(obj); }

/// a SEA_LEVEL locomotor keeps to the sea's surface (with its preferred height: the submarines under it)
inline Bool seaLevelLocomotors(const Object *obj) { return sage(obj); }

/// OpenCNC (rules 4, E210 12-08, the 12-07 order's 9-8 SEA_Z744; claude_docs/r47_result_C.md 4, r48_result_C.md 1: 744630 / 6FAF10, E1 + E2;
/// t33c E, E3) GGC_RA3_SEA_Z744_OLD=1: a SEA_LEVEL_SMOOTH_Z locomotor goes up and down on the sea at SeaLevelZSpeed's even pace, and its
/// physics lets it fall to the sea's level below it, as before; unset (a Red Alert 3 game of rules 4): 744630's step
/// (Locomotor::ra3SeaStepOn / ra3SeaStep) and the floor where it is (floorHeight)
inline Bool seaZ744Old()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SEA_Z744_OLD");
	return v != nullptr && v[0] == '1';
}
/// OpenCNC (rules 4, E210 12-08, the coordinator's sub-switch of SEA_Z744) GGC_RA3_SEA_Z744_AKULA_OLD=1: the sea-level locomotors without
/// EasingTakeOffAndLanding (the Akula's and the Yari's sets: NORMAL / LeavingFactory TakeOffAndLandingSpeed 0 -> 6FAF10's what is left /
/// 30 a frame, ATTACKING 1.5 halved within 1; E1 + E2 only, no recording) step as before (at once / SeaLevelZSpeed, the HEAD's floor);
/// the Sea-Wing's (with it; t33c E, E3) still 744630's. Asked only under SEA_Z744 (Locomotor::ra3SeaStepOn)
inline Bool seaZ744AkulaOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SEA_Z744_AKULA_OLD");
	return v != nullptr && v[0] == '1';
}

/// (2026-11-01, the new pathfinding survey) a SURFACE_RELATIVE_HEIGHT locomotor that does not fly (the Mecha Tengu's
/// on water) is on the ground at its height above the water, not airborne over the sea's floor
inline Bool surfaceRelativeOverWater(const Object *obj) { return sage(obj); }

/// (R5.12, R10.14) a unit that goes on water shows whether it is over it (MODELCONDITION_OVER_WATER), as hover
/// locomotors do
inline Bool showsOverWater(const Object *obj) { return sage(obj); }

/// (10-29, test4) a unit that can stop at once goes on at its speed to the very spot instead of crawling the last cell
inline Bool brakesWithoutCrawl(const Object *obj) { return sage(obj); }

/// (R11.5 (6)) an aircraft's lift reaches its height in the next frame (no swinging round it at 15 frames a second)
inline Bool liftReachesHeightNextFrame(const Object *obj) { return sage(obj); }

/// (10-30) the splash where it leaves or goes into the water (WaterTransitionFX)
inline Bool waterCrossingFX(const Object *obj) { return sage(obj); }

/// (R5.9) a locomotor with TakeOffAndLandingSpeed takes off and lands at its own pace (the Japanese transformers)
inline Bool ownTakeOffAndLanding(const Object *obj) { return sage(obj); }

}
