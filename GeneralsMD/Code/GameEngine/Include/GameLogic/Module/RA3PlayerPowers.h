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
// RA3PlayerPowers.h -- OpenCNC (Red Alert 3, R6.7 (3)): what the secret protocols' powers put on the map.
//
// RA3FlungUpdate (an object an OCL's FlingObject nugget throws: the Orbital Refuse's debris and meteors): it flies in a
// straight line, at the speed it was thrown with, to where it was thrown, and dies there (its death weapons go off).
// It has no physics of its own meanwhile.
//
//   Behavior = RA3FlungUpdate ModuleTag_RA3Flung
//   End
// OpenCNC (rules 4, E213 12-08, the 12-07 order's 9-4: OCP1-2; 7CFE10, 744BA0 / 6FAF10, E1) one an OCL makes with FALL_TO_GROUND
// (the balloon bomb, the rising balloon), its locomotor's z step given (the importer's RA3FallStep*: TakeOffAndLandingSpeed a frame,
// SlowDownDelta, SlowDownTime in seconds, EasingPercentage (-1: without EasingTakeOffAndLanding), PreferredHeight,
// PreferredHeightDamping), comes down (or up) by that step, held at its x, y, and is not killed by this module
// (ra3Descend; GGC_RA3_HEIGHT_DIE_OLD).
//
//   Behavior = RA3FlungUpdate ModuleTag_RA3Flung
//     RA3FallStepSpeed = 2
//     RA3FallStepDelta = 0.5
//     RA3FallStepTime = 0.5
//     RA3FallStepEasing = -1
//     RA3FallStepHeight = 0.1
//     RA3FallStepDamping = 1
//   End
//
// And its RA3HeightDie (rules 4, E213 12-08: Red Alert 3's HeightDieUpdate, 7AAAE0, E1; the balloon bomb's; GGC_RA3_HEIGHT_DIE_OLD):
// "<TargetHeight> <InitialDelay, frames> <TargetHeightIncludesStructures> <OnlyWhenMovingDown> <SnapToGroundOnDeath>": each update it
// dies (kill, NORMAL) the frame it is below TargetHeight over the ground (the water's surface; with TargetHeightIncludesStructures a
// bridge above it, and the tallest structure within its bounding sphere when that is taller than TargetHeight: that height over the
// ground), from InitialDelay on, not while contained; OnlyWhenMovingDown: only going down; SnapToGroundOnDeath: put on the ground (so
// too when it is under it). Part of this module, not one of its own (an update module more changes the update heap's shape: the
// order of the others' updates, rules 3's CRC).
//
//     RA3HeightDie = 2 0 1 0 0
//
//
// RA3BombardAreaUpdate (Red Alert 3's BombardAreaUpdate: the Orbital Refuse, the Balloon Bombs): it fires Weapon
// MaxShots times at the ground round itself, between SpreadMin and SpreadMax away, DelayMin..DelayMax apart (the
// first too after one such wait).
// OpenCNC (rules 4, E228 12-11, the third cycle's L3 BOMBARD_OFFSETS: R49-25 (5), 76FAF0 / 7AA030 E1 + E2) as the original's: its MaxShots
// offsets drawn as it is made, x and y each a whole number in [-trunc(SpreadMax), trunc(SpreadMax)] (SpreadMin not used), each shot at
// its own position plus its offset, its own z; GGC_RA3_BOMBARD_OFFSETS_OLD=1: as above.
//
//   Behavior = RA3BombardAreaUpdate ModuleTag_RA3BombardArea
//     Weapon = RA3_OrbitalRefuseSatelliteWeapon
//     MaxShots = 3
//     DelayMin = 200
//     DelayMax = 1000
//     SpreadMin = 0
//     SpreadMax = 100
//   End
//
// RA3SuckUpObjectsUpdate (Red Alert 3's SuckUpObjectsUpdate: the Magnetic Satellite): after InitialDelay, for Duration,
// what its Filter takes within Radius of it is lifted (held, and LIFTED_INTO_AIR) up to DeathHeight above the ground,
// where it dies; it lifts them at a pace that brings them there by the end of the Duration (LiftVelocity: Red Alert 3's
// units are not known). When it ends or dies first, what it held falls.
//
//   Behavior = RA3SuckUpObjectsUpdate ModuleTag_RA3SuckUp
//     InitialDelay = 500
//     Duration = 8000
//     Radius = 30
//     DeathHeight = 450
//     Filter = ANY +VEHICLE ...
//   End
//
// RA3SqueezeFlingUpdate (Red Alert 3's SqueezeFlingUpdate: the Magnetic Singularity): every DelayBetweenVictims it takes
// the nearest that its Filter takes within EffectDistance (not a structure: those stay) and draws it in, faster and
// faster (GatherAcceleration a frame), to HeightOffGround above its middle, where it is crushed (it dies).
//
//   Behavior = RA3SqueezeFlingUpdate ModuleTag_RA3SqueezeFling
//     DelayBetweenVictims = 300
//     EffectDistance = 200
//     GatherAcceleration = 0.2
//     HeightOffGround = 50
//     Filter = ANY +STRUCTURE +INFANTRY +VEHICLE -UNATTACKABLE
//   End
//
// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08, r49_result_A-cont 7-2 / 7-5; GGC_RA3_SQUEEZE_KILL_OLD) in a Red Alert 3 game
// of rules 4 the original's way instead (7DE9F0): the effect at HeightOffGround over the ground each frame; a scan every
// trunc(15 x RA3ScanTime) frames (Filter, within EffectDistance, not itself, not dying, the effect's OFF_MAP): the new ones to a
// waiting list, a record no longer found let go, the list nearest first; every Rand(1, trunc(15 x RA3DelayTime)) frames (drawn
// with the list empty too) the head gets a record and an RA3ArmTemplate object; a record: 15 frames squeezed, then RA3KillFilter's
// die on the spot (TESLA / ELECTROCUTED), the others get the AI's busy state and EMP for good and are drawn in to the centre
// (GatherAcceleration, not past it); let go (out of the scan, the effect gone): EMP cleared, the AI reset, the arm killed.
// (E238 12-12, L5b SQUEEZE_SCAN: t50a s2, R50TC-13, E3 + E2 7DAA2E-7DAAB6; GGC_RA3_SQUEEZE_SCAN_OLD) the scan's interval as the original's:
// trunc(trunc(RA3ScanTime) x 15), the seconds cut first: 0.2 s -> 0 -> a scan every frame (the original's quirk, kept); =1: as above.
//
//     RA3ScanTime = 0.2
//     RA3DelayTime = 0.3
//     RA3KillFilter = ANY +INFANTRY -THING:SovietScoutVehicle
//     RA3ArmTemplate = SovietTeslaSingularity
//
// RA3DestroyObjectsUpdate (Red Alert 3's DestroyObjectsUpdate: the Time Bomb's): at once, what its ObjectFilter takes
// within Radius is taken off the map (not killed).
//
//   Behavior = RA3DestroyObjectsUpdate ModuleTag_RA3DestroyObjects
//     Radius = 500
//     Filter = NONE +CIVILIAN_UNIT
//   End
//
// RA3ParabolicCurveUpdate (R6.7 (4): Red Alert 3's ParabolicCurveUpdate, an airstrike's bomber: the Precision Strike, the
// Desolator Airstrike, Natasha's bombing run). An OCL's ParabolicCurve nugget (RA3ParabolicCurve) makes the bomber and
// launches it: out of play (hidden, masked) for the InitialDelay, then it flies in a straight line, at an even speed, from
// StartDistance before the target to EndDistance past it, coming down from CruiseHeight to AttackHeight over the target
// (above its ground) and climbing back; it drops its primary weapon on the target when it is in range and the weapon is
// ready (a clip that does not reload: once); then on at CruiseHeight till it is off the map, where it is taken away.
// With TrackTarget it flies at the target object (the power's) while it lives. It is held all the while (its AI does not
// fly it).
//
//   Behavior = RA3ParabolicCurveUpdate ModuleTag_RA3ParabolicCurve
//   End
//
// RA3StrafeAreaUpdate (R6.7 (5): Red Alert 3's StrafeAreaUpdate and StrafeAreaTargetChooser: the Final Squadron's
// planes, the Surveillance Sweep). Sent at a place (an OCL's StrafeAreaSquad nugget, RA3StrafeAreaSquad, or a CreateObject
// with RA3StrafeMove), it flies straight at its own point (the place, with its offset in the squad) at its locomotor's
// speed, Height above the ground (it has no physics: its AI cannot fly it; it is not held, so that its other weapons, its
// FireWeaponUpdate, still fire: the planes' guns, the sweep's reveals). PreattackDistance from there it attacks: Weapon at a
// target within Radius of the place (with UseTargetChooser: one ChooserFilter takes, the squad spread over them, its
// place in the squad deciding which; none: a random point within Radius, RandomPositionOnOverflow), a weapon that is the
// plane itself (ProjectileSelf: the kamikaze dive, RA3SelfProjectileUpdate takes over) or one it fires there. Without a
// weapon, or after firing one, it flies on straight ahead (FLEE_STRAIGHT_AHEAD) till it is off the map, where it is
// taken away.
//
//   Behavior = RA3StrafeAreaUpdate ModuleTag_RA3StrafeArea
//     Weapon = RA3_JapanFinalSquadronAircraftKamikazeAttack
//     Radius = 400
//     PreattackDistance = 500
//     UseTargetChooser = Yes
//     ChooserFilter = ALL ENEMIES -INFANTRY
//     RandomPositionOnOverflow = Yes
//   End
// OpenCNC (rules 4, E212 12-08, the 12-07 order's 9-5: R48B-4 fsq48, E1) under rules 4 its Preattack frame (799BD0) asks the seed
// the power made at the place (RA3StrafeChooser below; GGC_RA3_STRAFE_CHOOSER_OLD) for its target, and from its next update it
// fires as the original's state 2 (799CC0; GGC_RA3_STRAFE_DIVE_OLD): its weapon in reach, at its point (RA3JitterOffset), then the
// dive's states 3 and 4 (RA3DivingFloor, RA3MinRadius: the preferred heights, logged only).
//
// RA3StrafeChooser (rules 4, E212 12-08: Red Alert 3's StrafeAreaTargetChooser, a passive module; 77D440 / 764350 / 6E5670 / 705660,
// E1): the first time a plane asks it lists what Filter takes within Radius of it (SPHERE), in the query's order; then each plane
// gets the first listed that has been given fewer times than the first one (at least once), else the first again while its count
// is below MaxAttacksPerTarget (-1: no limit); none, or the one given dead: with RandomPositionOnOverflow a point within Radius of
// it (two draws), else none. The importer gives it to what has a StrafeAreaTargetChooser (GGC_RA3_STRAFE_CHOOSER_OLD unset).
//
//   Behavior = RA3StrafeChooser ModuleTag_RA3StrafeChooser
//     Radius = 50
//     MaxAttacksPerTarget = 2
//     RandomPositionOnOverflow = Yes
//     Filter = ALL ENEMIES -INFANTRY
//   End
//
//
// RA3LineSegmentDamageUpdate (R6.10 (2): Red Alert 3's LineSegmentDamageUpdate, the Irradiate Target power's damage dealer
// on its unit): while it has RequiredStatus (ATTACHED) and is not more than MaxHeight above the ground it leaves a node
// every Distance of the way (NodeFX there), each for NodeLifetime; every DamageInterval, Damage to each object Filter
// takes that is within Tolerance (and its own radius) of the line through the nodes, but not one with any of
// ForbiddenDamageStatus (IRRADIATED: the unit itself). The trail stays after the unit is dead, until its nodes are gone.
//
//   Behavior = RA3LineSegmentDamageUpdate ModuleTag_RA3LineSegment
//     NodeLifetime = 10000
//     DamageInterval = 100
//     Distance = 25
//     Damage = 10
//     DamageType = RADIATION
//     DeathType = IRRADIATED
//     Tolerance = 10
//     MaxHeight = 5
//     ForbiddenDamageStatus = IRRADIATED
//     RequiredStatus = ATTACHED
//     Filter = ANY +VEHICLE +HUGE_VEHICLE +INFANTRY +STRUCTURE +SHIP -AIRCRAFT -SUBMARINE
//     NodeFX = RA3FX_FX_ToxicCorrosionTrail
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class FXList;
class WeaponTemplate;
class ThingTemplate;	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL) RA3SqueezeFlingUpdate::armObjectsOf

//-------------------------------------------------------------------------------------------------
class RA3FlungUpdateModuleData : public UpdateModuleData
{
public:
	Bool m_orientToFlight = FALSE;   ///< (2026-10-29) pointed along its way (pitched too), not only turned to it about z
	/// OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2) its locomotor's z step (6FAF10's data, 744BA0's height), the importer's RA3FallStep*;
	/// given only with GGC_RA3_HEIGHT_DIE_OLD unset at the import
	Bool m_ra3FallStep = FALSE;
	Real m_ra3FallSpeed = 0.0f;      ///< TakeOffAndLandingSpeed, a logic frame's (may be below 0: the rising balloon's -1)
	Real m_ra3FallDelta = 0.0f;      ///< TakeOffAndLandingSlowDownDelta
	Real m_ra3FallTime = 2.0f;       ///< TakeOffAndLandingSlowDownTime, seconds
	Real m_ra3FallEasing = -1.0f;    ///< EasingPercentage with EasingTakeOffAndLanding; below 0: without
	Real m_ra3FallHeight = 0.0f;     ///< PreferredHeight
	Real m_ra3FallDamping = 1.0f;    ///< PreferredHeightDamping
	/// (E213, 9-4 HEIGHT_DIE: R48B-9 blb48; 7AAAE0's data E1) the importer's RA3HeightDie: HeightDieUpdate's TargetHeight (+8), InitialDelay
	/// (+12, frames), TargetHeightIncludesStructures (+16), OnlyWhenMovingDown (+17), SnapToGroundOnDeath (+18)
	Bool m_ra3HeightDie = FALSE;
	Real m_ra3HdTarget = 0.0f;
	UnsignedInt m_ra3HdDelay = 0;
	Bool m_ra3HdStructures = FALSE;
	Bool m_ra3HdMovingDown = FALSE;
	Bool m_ra3HdSnap = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3FlungUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FlungUpdate, "RA3FlungUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3FlungUpdate, RA3FlungUpdateModuleData )

public:
	RA3FlungUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3FlungUpdate *of(const Object *obj);
	/// it flies to `to` at `speed` a logic frame, and dies there; (V3) after `delayFrames`, hidden until then. (P2) With
	/// its physics in Red Alert 3's ballistic flight: along the physics' curve (757840: apex 0.5, `speed` a sample's arc;
	/// held still while it waits)
	void launch(const Coord3D &to, Real speed, UnsignedInt delayFrames = 0);
	/// OpenCNC (E150 12-05, the OCL package 2: the scenario's "expect <a> flungto"; reads only) where it flies to
	const Coord3D &ra3To() const { return m_to; }
	/// OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2) a Red Alert 3 game of rules 4 with GGC_RA3_HEIGHT_DIE_OLD not 1 and its step given
	Bool ra3CanDescend() const;
	/// (E213) from now on its z goes by its locomotor's step toward `goal`'s ground (744BA0 / 6FAF10), at goal's x, y; it is not killed
	/// by the step (its RA3HeightDie)
	void ra3Descend(const Coord3D &goal);
	/// (E213, 9-4 HEIGHT_DIE) a Red Alert 3 game of rules 4 with GGC_RA3_HEIGHT_DIE_OLD not 1
	static Bool ra3HeightDieOn();

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	Coord3D m_to;
	Real m_speed;
	Bool m_flying;
	UnsignedInt m_waitUntil = 0;	///< (V3) the frame it starts flying (the nugget's InitialDelay)
	Bool m_curve = FALSE;			///< (P2) its physics flies it (along the curve); dies when that lands

	void startCurve();	///< (P2)
	Bool m_ra3Descend = FALSE;   ///< (rules 4, E213 12-08) ra3Descend's way
	Real m_ra3Z = 0.0f;          ///< (E213) its z by the step (not our physics')
	UpdateSleepTime ra3DescendStep();	///< (E213) one frame of it
	Bool m_ra3HdStarted = FALSE;     ///< (E213, HEIGHT_DIE) its first look has been (the start frame set)
	UnsignedInt m_ra3HdStart = 0;    ///< (E213) the frame it begins to look (its first update's + InitialDelay)
	Bool m_ra3HdDied = FALSE;        ///< (E213) it has killed its object (7AAAE0's +20)
	Real m_ra3HdLastZ = 0.0f;        ///< (E213) its z the update before (OnlyWhenMovingDown)
	Bool ra3HeightDie();			///< (E213) 7AAAE0's look this update; TRUE: killed now
};

//-------------------------------------------------------------------------------------------------
class RA3BombardAreaUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_weaponName;
	Int m_maxShots = 1;
	UnsignedInt m_delayMin = 0;    ///< frames
	UnsignedInt m_delayMax = 0;
	Real m_spreadMin = 0.0f;
	Real m_spreadMax = 0.0f;
	Int m_ra3DelayLo = -1;	///< OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW) RA3DelayFramesMin: trunc(15 x TimeDelayRange Low) (-1: none)
	Int m_ra3DelayHi = -1;	///< (E203) RA3DelayFramesMax: trunc(15 x High)
	Bool m_ra3UsePlayerStore = FALSE;	///< OpenCNC (rules 4, E241 12-13, BOMBARD_PLAYER_STORE: R50-39) RA3UsePlayerStore (UsePlayerStore)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3BombardAreaUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3BombardAreaUpdate, "RA3BombardAreaUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3BombardAreaUpdate, RA3BombardAreaUpdateModuleData )

public:
	RA3BombardAreaUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;

	/// OpenCNC (rules 4, E257 12-14, the fourth cycle's no. 7 STORE_CONSUME: R51-62 = R51E-57 / -58; 77C770 -> 6E5630(&n, ConsumeItem), E2) a
	/// new object whose template has a RenderStoredThingTemplate with ConsumeItem (ThingTemplate::hasRA3ConsumeStoreItem: the Orbital Refuse's
	/// random debris) takes the last of its player's store at its birth (Object::initObject); a Red Alert 3 game of rules 4 with
	/// GGC_RA3_BOMBARD_PLAYER_STORE_OLD and GGC_RA3_STORE_CONSUME_OLD not 1, not while a save is loaded
	static void ra3StoreConsumeOnBirth(Object *obj);

private:
	UnsignedInt nextDelay() const;
	UnsignedInt ra3NextDelay() const;	///< (E203, BOMBARD_DRAW) one logic draw in RA3DelayFramesMin..Max (lo >= hi: lo, no draw)
	static Bool ra3BombardDrawOn();	///< (E203) a Red Alert 3 game of rules 4 unless GGC_RA3_BOMBARD_DRAW_OLD=1
	static Bool ra3BombardOffsetsOn();	///< (E228 12-11, L3) a Red Alert 3 game of rules 4 unless GGC_RA3_BOMBARD_OFFSETS_OLD=1
	ICoord2D ra3DrawOffset() const;	///< (E228, BOMBARD_OFFSETS) two logic draws, x then y, each in [-trunc(SpreadMax), trunc(SpreadMax)]

	Int m_shots;
	UnsignedInt m_nextFrame;
	std::vector<ICoord2D> m_ra3Offsets;	///< (E228, BOMBARD_OFFSETS) the offsets drawn as it was made, one a shot (saved: version 2)
};

//-------------------------------------------------------------------------------------------------
class RA3SuckUpObjectsUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_initialDelay = 0;   ///< frames
	UnsignedInt m_duration = 0;
	Real m_radius = 10.0f;
	Real m_deathHeight = 420.0f;
	Real m_liftVelocity = 1.0f;       ///< (P2) the curve's speed (a sample's arc)
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SuckUpObjectsUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SuckUpObjectsUpdate, "RA3SuckUpObjectsUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SuckUpObjectsUpdate, RA3SuckUpObjectsUpdateModuleData )

public:
	RA3SuckUpObjectsUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	void release();   ///< what it holds falls

	UnsignedInt m_start;
	UnsignedInt m_end;
	std::vector<ObjectID> m_held;
};

//-------------------------------------------------------------------------------------------------
class RA3SqueezeFlingUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_delayBetweenVictims = 9;   ///< frames
	Real m_effectDistance = 125.0f;
	Real m_gatherAcceleration = 0.01f;
	Real m_heightOffGround = 50.0f;
	WeaponObjectFilter m_filter;
	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08; 4716C0's fields, r49_result_A-cont 7-3) read under rules 4 only
	// (RA3SqueezeFlingUpdate::ra3SqueezeOn)
	Real m_ra3ScanTime = 0.2f;              ///< RA3ScanTime: ScanTime, seconds (+8; the scan every trunc(trunc(it) x 15) frames, 7DAA10: E238 SQUEEZE_SCAN; =1 trunc(15 x it))
	Real m_ra3DelayTime = 0.3f;             ///< RA3DelayTime: DelayBetweenVictimsTime, seconds (+0xC; Rand(1, trunc(15 x it)), 7DE8E0)
	WeaponObjectFilter m_ra3KillFilter;     ///< RA3KillFilter: KillFilter (+0x98; none: nothing killed, 7CF1B0)
	AsciiString m_ra3ArmTemplate;           ///< RA3ArmTemplate: ArmTemplate (+0x1C; an object made for each record, 7DDB60)
	Real m_ra3ModelLength = 100.0f;         ///< RA3ModelLength: ModelLength (+0x24; arm drawn scale = dist / ModelLength, 0x7BC230)
	AsciiString m_ra3VictimShader;          ///< RA3VictimShader: VictimShader
	struct RA3ParticleBonePair { AsciiString srcBone; AsciiString dstBone; AsciiString particleSys; };
	std::vector<RA3ParticleBonePair> m_ra3Particles; ///< ParticleData entries

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SqueezeFlingUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SqueezeFlingUpdate, "RA3SqueezeFlingUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SqueezeFlingUpdate, RA3SqueezeFlingUpdateModuleData )

public:
	RA3SqueezeFlingUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

	/// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL) the arm objects its modules name (RA3ArmTemplate): RA3Game::prepareMap imports
	/// those the engine has not got, last (the others' template numbers stay), in a rules-4 game with the switch unset only
	static std::vector<AsciiString> armObjectsOf(const ThingTemplate *t);
	/// a Red Alert 3 game of rules 4 (Pathfinder::ra3Rules4Game) and GGC_RA3_SQUEEZE_KILL_OLD not 1: the original's way (ra3Update)
	static Bool ra3SqueezeOn();

private:
	struct Victim
	{
		ObjectID id = INVALID_ID;
		Real speed = 0;
	};
	std::vector<Victim> m_victims;
	UnsignedInt m_nextVictim;

	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08; the original's record 7DDB60, 68 bytes, E1) one victim
	struct Ra3Record
	{
		ObjectID victim = INVALID_ID;   ///< +44 (cleared when it is killed: "not found" from the next frame, mode 1)
		ObjectID arm = INVALID_ID;      ///< +48 its arm object
		Int mode = 0;                   ///< +52: 0 squeezed, 1 its victim gone (the arm's count), 2 done (EMPed, drawn in)
		Int count = 15;                 ///< +60 (CB1580 = 15, read only, E2)
		Real speed = 0;                 ///< +64 the pull's speed
		Coord3D pos;                    ///< +32..+40 its victim's place, each frame (the arm faces it)
	};
	UpdateSleepTime ra3Update();
	void ra3Scan(const RA3SqueezeFlingUpdateModuleData *d, UnsignedInt now);
	void ra3MakeRecord(const RA3SqueezeFlingUpdateModuleData *d, Object *victim);
	void ra3Dispatch(const RA3SqueezeFlingUpdateModuleData *d, size_t i);
	void ra3Pull(const RA3SqueezeFlingUpdateModuleData *d, Ra3Record &r, Object *victim);
	void ra3ArmStep(size_t i);
	void ra3Release(const Ra3Record &r);
	void ra3ReleaseAll();
	std::vector<Ra3Record> m_ra3Records;    ///< +52..+56
	std::vector<ObjectID> m_ra3Pending;     ///< +36..+40 the ones waiting, nearest first
	Int m_ra3Interval = 0;                  ///< +68 (0 at the start: a record at its first update, 799A70, E2)
	UnsignedInt m_ra3NextScan = 0;          ///< +72 (0 at the start: a scan at its first update, 799A70, E2)
};

//-------------------------------------------------------------------------------------------------
class RA3DestroyObjectsUpdateModuleData : public UpdateModuleData
{
public:
	Real m_radius = 0.0f;
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3DestroyObjectsUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DestroyObjectsUpdate, "RA3DestroyObjectsUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DestroyObjectsUpdate, RA3DestroyObjectsUpdateModuleData )

public:
	RA3DestroyObjectsUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
};

//-------------------------------------------------------------------------------------------------
class RA3ParabolicCurveUpdateModuleData : public UpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p) { UpdateModuleData::buildFieldParse(p); }
};

//-------------------------------------------------------------------------------------------------
class RA3ParabolicCurveUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ParabolicCurveUpdate, "RA3ParabolicCurveUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ParabolicCurveUpdate, RA3ParabolicCurveUpdateModuleData )

public:
	struct Flight
	{
		Coord3D target;            ///< where it strikes (the offset in)
		ObjectID targetID = INVALID_ID;   ///< followed while it lives (TrackTarget)
		Coord3D offset;            ///< (from the followed object: forward, to the left)
		Real dirX = 1, dirY = 0;   ///< the way it flies
		UnsignedInt delay = 0;     ///< frames out of play first
		UnsignedInt approach = 1;  ///< frames from the start to the target
		Real startDistance = 0, endDistance = 0;
		Real cruiseHeight = 0, attackHeight = 0;
	};

	RA3ParabolicCurveUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3ParabolicCurveUpdate *of(const Object *obj);
	/// it starts at the beginning of its curve (placed there), out of play for the delay
	void launch(const Flight &f);

	/// the object an at-object power is used on (OCLSpecialPower sets it while it makes its OCL; INVALID_ID otherwise)
	static ObjectID powerTarget() { return s_powerTarget; }
	static void setPowerTarget(ObjectID id) { s_powerTarget = id; }

	/// OpenCNC (rules 4, E146 12-04, spec A: r46_result_A 2-(a); 746C60 / 73D8E0 / 7B9F60 / 7576E0, E1 + E2; claude_docs/chronopkg_1204.md)
	/// the original's curve (a Red Alert 3 game of rules 4, GGC_RA3_PP_CURVE_OLD not 1): the target (T), the place it comes from (S:
	/// PPW-2's nearest construction yard not made, the power's way or its maker's place: STAND-IN), the OCL's seconds and rolls
	struct RA3Curve
	{
		Coord3D target, source, offset;
		ObjectID targetID = INVALID_ID;
		Real initialDelay = 0, approachTime = 1, startDistance = 0, endDistance = 0, cruiseHeight = 0, attackHeight = 0;
		Real approachRoll = 0, leaveRoll = 0;
	};
	static Bool ra3CurveOn();
	/// 73D8E0: its curve worked out, its first wake InitialDelay later (it waits where it was made)
	void ra3Launch(const RA3Curve &c);

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	enum Phase { WAITING, APPROACHING, LEAVING, AWAY, DONE };
	void setOutOfPlay(Bool on);
	Real heightAt(Real groundZ) const;

	static ObjectID s_powerTarget;

	Flight m_flight;
	Int m_phase;
	UnsignedInt m_startFrame;
	Real m_speed;       ///< a frame
	Real m_progress;    ///< APPROACHING: how far it is from the start (of StartDistance); LEAVING: past the target
	Real m_groundZ;     ///< the target's ground
	UnsignedInt m_awayFrames;
	// OpenCNC (rules 4, E146 12-04, spec A) the original's curve (ParabolicCurveUpdate +0x24..+0xA0)
	UpdateSleepTime ra3Update();
	Bool ra3GiveUp() const;
	void ra3HandWeapon(Bool giveUp);
	Bool m_ra3On;
	Coord3D m_ra3T;          ///< +0x24 the target (its z the water's or the ground's)
	Coord3D m_ra3P;          ///< +0x6C where it is
	Coord3D m_ra3V;          ///< +0x78 its step
	Coord3D m_ra3Q;          ///< +0x84 where it was
	Real m_ra3Total;         ///< +0x90 |P1 - P0|
	Real m_ra3Turn;          ///< +0x94 |T - P0| / the total
	Real m_ra3Dist;          ///< +0x98 how far it went
	Real m_ra3Step;          ///< +0x9C |T - P0| / (15 x ApproachTime)
	Real m_ra3Cruise, m_ra3Attack, m_ra3ApproachRoll, m_ra3LeaveRoll;
	ObjectID m_ra3Target;    ///< +0x48 (TRACK_TARGET_OBJECT)
	Bool m_ra3Handed;        ///< +0xA0 its target handed to its weapon
	UnsignedByte m_ra3HandAge = 0;   ///< (rules 4, E259 12-14, PP_CURVE_HAND_REACH) its updates since the hand (up to 2: the shot)
};

//-------------------------------------------------------------------------------------------------
class RA3StrafeAreaUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_weaponName;
	Real m_radius = 0.0f;
	Real m_preattackDistance = 0.0f;
	Bool m_useTargetChooser = FALSE;
	WeaponObjectFilter m_chooserFilter;
	Bool m_randomPositionOnOverflow = FALSE;
	/// OpenCNC (rules 4, E133 12-01, BTN-2's logic half: 6F69C0, E1) Options' FLEE_STRAIGHT_AHEAD (bit 0; the importer's
	/// RA3FleeStraightAhead): its way out ends where its line leaves the playable area (GGC_RA3_SWEEP_PATHLINE_OLD)
	Bool m_ra3FleeStraightAhead = FALSE;
	/// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE: R48B-4; 4319A0's offsets E2) MinRadius (+20), DivingFloor (+36),
	/// TargetJitterOffset (+44): the importer's RA3MinRadius / RA3DivingFloor / RA3JitterOffset, read only under
	/// GGC_RA3_STRAFE_DIVE_OLD unset
	Real m_ra3MinRadius = 0.0f;
	Real m_ra3DivingFloor = 0.0f;
	Real m_ra3JitterOffset = 0.0f;
	/// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-5 STRAFE_NOIDLE: R50-18 = R50D-36) Options' CANNOT_IDLE (bit 3; the importer's
	/// RA3CannotIdle): the command "stop" not taken (ra3IgnoresIdle; read only under GGC_RA3_STRAFE_NOIDLE_OLD unset)
	Bool m_ra3CannotIdle = FALSE;
	Int m_ra3ShotsPerFrame = 1;	///< (Route 1 R1-1, 0x799CC0+127) ShotsToFirePerFrame (+48)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StrafeAreaUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StrafeAreaUpdate, "RA3StrafeAreaUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StrafeAreaUpdate, RA3StrafeAreaUpdateModuleData )

public:
	RA3StrafeAreaUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3StrafeAreaUpdate *of(const Object *obj);
	/// it goes for `aim` (its point of the place `center`), the way dirX, dirY, `height` above the ground; `index`: its
	/// place in its squad
	/// (rules 4, E133 12-01, BTN-2's logic half: Rec_store48 740DF0 / 6F69C0, E1; GGC_RA3_SWEEP_PATHLINE_OLD) from: where an OCL's
	/// object sent at its point was made (MOVE_USES_STRAFE_UPDATE: the Surveillance Sweep's start): made by the two-place path
	/// line (s_ra3PathLineMade) with FLEE_STRAIGHT_AHEAD, its way out ends where the line from there through its point leaves
	/// the playable area (ra3ClipRayToPlayable(a = from, b = aim)), and it is taken away there (STAND-IN: how the original's goes
	/// then, E0); else (a squad's planes, one made as before) as before
	void strafe(const Coord3D &center, const Coord3D &aim, Real dirX, Real dirY, Real height, Int index, const Coord3D *from = nullptr);
	/// OpenCNC (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.4; W3DTerrainLogic +0x44 85BC70, 5C61A0, E1 + E2) where
	/// the ray from b away from a leaves the playable area (the union of the map's boundaries x 10; ours TerrainLogic::getExtent,
	/// the boundary in use: the same for a map of one boundary, STAND-IN for more): b strictly inside it, else FALSE; single
	/// precision in the original's order (the top, the right, the bottom, the left: the first that hits), on the edge (not
	/// pushed out), z the ground there; FALSE: none
	static Bool ra3ClipRayToPlayable(Coord3D *out, const Coord3D &a, const Coord3D &b);
	/// (rules 4, E133 12-01) TRUE while OCLSpecialPower::ra3DoSpecialPowerAtPoints makes the path line's objects (only under rules
	/// 4, GGC_RA3_SWEEP_PATHLINE_OLD not 1): strafe gives them their way out's end
	static Bool s_ra3PathLineMade;
	/// OpenCNC (rules 4, E212 12-08, 9-5) a Red Alert 3 game of rules 4 with GGC_RA3_STRAFE_DIVE_OLD (the original's states 2 to 4:
	/// 799CC0 / 710E30 / 710F00) / GGC_RA3_STRAFE_CHOOSER_OLD (the seed's choice: 78A630 / 77D440) not 1
	static Bool ra3DiveOn();
	static Bool ra3ChooserOn();
	/// OpenCNC (rules 4, E236 12-12, L5 9-5 STRAFE_NOIDLE: 721AD0, E2) the AI's command "stop" (AICMD_IDLE) is not done for obj: a Red
	/// Alert 3 game of rules 4, GGC_RA3_STRAFE_NOIDLE_OLD not 1, obj with this module and CANNOT_IDLE (the Final Squadron's planes)
	static Bool ra3IgnoresIdle(const Object *obj);
	/// OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 STRAFE_SQUAD: R51-74 = R51TE-1..-3, E3) a Red Alert 3 game of rules 4 with
	/// GGC_RA3_STRAFE_SQUAD_OLD not 1: a squad made in one place in the original's formation (ObjectCreationList's StrafeAreaSquad)
	static Bool ra3SquadOn();
	/// (E259, STRAFE_SQUAD: R51TE-3, E3: the steps 1.667, 3.333 ... 13.333 from the eighth, the first in the frame it was made) a squad's
	/// plane: each update's step min(n / 8, 1) of its speed, n its steps with this one
	void ra3SquadStart() { m_ra3Steps = 0; }
	/// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 "the Final Squadron and the wrecks": R52-26 = R52B-2 / -4, r52_result_B 1-2 /
	/// 1-3; 7AF3C0 / 740DF0 / 691690 E2, 693A00 / 68DC60 E1, t51e's ten planes 10 / 10 by that code's rule, E3) under STRAFE_SQUAD's new
	/// way, each with its own switch not 1. GGC_RA3_STRAFE_INTER_WORLD_OLD: InterOffset in the world's axes, not turned by the way, added to
	/// the making point and to the entry point; the planes' z the making point's ground + Height. GGC_RA3_STRAFE_CLAIM_OLD: a plane's
	/// entry point is the units' own move-end pick (Pathfinder::ra3AirGoalSpread: the cell of 20, the laps from +x, other aircraft's
	/// claims counting: another squad's planes, aircraft stopped there) and claimed, not the fit's formula of E259
	static Bool ra3SquadWorldOn();
	static Bool ra3SquadClaimOn();
	/// (E270 12-16, PP_SECONDARY: R52B-3) TRUE while OCLSpecialPower makes its OCL from the offset start (OCLSpecialPower::ra3OffsetStart;
	/// only under rules 4, GGC_RA3_PP_SECONDARY_OLD not 1): the OCL's primary place is where its objects are made, the secondary the target
	static Bool s_ra3SecondaryMade;

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	enum Phase { IDLE, APPROACHING, ATTACKED, FLEEING, DONE };
	void attack();
	/// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_DIVE) the original's states 2, 3 and 4 (799CC0, 710E30, 710F00), after Phase's
	enum { RA3_STRAFING = DONE + 1, RA3_PULLING_UP, RA3_PULLED };
	void ra3Attack(const WeaponTemplate *w);          ///< (E212) its Preattack frame the dive way (799BD0): its target, then state 2
	void ra3SeedChoice(Coord3D &at, Object *&victim);  ///< (E212) the seed's choice (78A630 / 77D440); STRAFE_CHOOSER
	void ra3HeadChoice(Coord3D &at, Object *&victim);  ///< (E212) the HEAD's choice (attack()'s), for the dive way with CHOOSER=1
	void ra3StrafeFrame(const Coord3D &pos);           ///< (E212) state 2 (799CC0: 6F6830, the weapons, its end)
	void ra3PullFrame(const Coord3D &pos);             ///< (E212) state 3 (710E30 / 6F68D0)
	/// (rules 4, E247 12-13, STRAFE_FIRE_FRAME) its shot at its point (TargetJitterOffset, the surface; a ProjectileSelf launches the plane
	/// itself: TRUE, state ATTACKED); E212's, out of ra3StrafeFrame
	Bool ra3StrafeShot(const WeaponTemplate *w);

	Int m_phase;
	Coord3D m_center;
	Coord3D m_aim;
	Real m_dirX, m_dirY;
	Real m_height;
	Real m_speed;      ///< a frame
	Int m_index;
	UnsignedInt m_fleeFrames;
	Bool m_ra3Flee;          ///< (rules 4, E133 12-01) its way out ends at m_ra3FleeAt (strafe's from, FLEE_STRAIGHT_AHEAD)
	Coord3D m_ra3FleeAt;
	Coord3D m_ra3Start;      ///< (rules 4, E212 12-08) where state 2 began (+96)
	Coord3D m_ra3PullStart;  ///< (E212) where state 3 began (+108)
	Real m_ra3Height;        ///< (E212) its preferred height in states 2 / 3 (logged only: STAND-IN, it keeps m_height)
	Bool m_ra3Fired;         ///< (E212) its weapon fired in state 2 (STAND-IN for the weapon's readiness: one shot)
	Bool m_ra3FirePending;   ///< (rules 4, E247 12-13, STRAFE_FIRE_FRAME) handed in state 2: fired at the start of its next update
	Int m_ra3Steps = 8;      ///< (rules 4, E259 12-14, STRAFE_SQUAD) its steps so far (a squad's from 0: ra3SquadStart; 8 and more: its speed)
};

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER: R48B-4 fsq48; 471D40's offsets E2) StrafeAreaTargetChooser's data: Radius
/// (+8), MaxAttacksPerTarget (+12, -1: none), OverflowOptions bit 0 CHOOSE_RANDOM_POSITION (+16), ObjectFilter (+20)
class RA3StrafeChooserModuleData : public BehaviorModuleData
{
public:
	Real m_radius = 0.0f;
	Int m_maxAttacks = -1;
	Bool m_overflowRandom = FALSE;
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER) Red Alert 3's StrafeAreaTargetChooser (vtable C30280): asked by a plane at its
/// Preattack frame (RA3StrafeAreaUpdate::ra3SeedChoice); no update
class RA3StrafeChooser : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StrafeChooser, "RA3StrafeChooser" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StrafeChooser, RA3StrafeChooserModuleData )

public:
	RA3StrafeChooser( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3StrafeChooser *of(const Object *obj);
	/// 77D440: a target for `plane` (TRUE: `at` its place now, `victim` it; or a random point, `victim` none); FALSE: none (`at`
	/// unchanged)
	Bool pick(const Object *plane, Coord3D &at, Object *&victim);

private:
	void build();          ///< 764350: the list, once
	ObjectID take();       ///< 6E5670: the next one handed out (none: INVALID_ID)
	struct Entry { ObjectID id; UnsignedByte count; };
	std::vector<Entry> m_table;    ///< +20..+28: {id, count} (the count a byte)
	Bool m_built;                  ///< +36
};

//-------------------------------------------------------------------------------------------------
class RA3LineSegmentDamageUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_nodeLifetime = 300;     ///< frames
	UnsignedInt m_damageInterval = 3;     ///< frames
	Real m_distance = 25.0f;
	Real m_damage = 0.0f;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	Real m_tolerance = 10.0f;
	Real m_maxHeight = 0.0f;
	std::vector<AsciiString> m_forbiddenDamageStatus;
	std::vector<AsciiString> m_requiredStatus;
	WeaponObjectFilter m_filter;
	const FXList *m_nodeFX = nullptr;
	const WeaponTemplate *m_weapon = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LineSegmentDamageUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LineSegmentDamageUpdate, "RA3LineSegmentDamageUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LineSegmentDamageUpdate, RA3LineSegmentDamageUpdateModuleData )

public:
	RA3LineSegmentDamageUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// (its trail goes on while it dies slowly)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	struct Node
	{
		Coord3D pos;
		UnsignedInt until = 0;
	};
	void hurt();

	std::vector<Node> m_nodes;
	UnsignedInt m_nextDamage;
};
