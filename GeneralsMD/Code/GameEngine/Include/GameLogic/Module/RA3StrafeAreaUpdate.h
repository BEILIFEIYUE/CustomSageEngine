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

#pragma once

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3Weapon;
class Weapon;

class RA3StrafeAreaUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_weaponName;
	Real m_radius = 0.0f;
	Real m_preattackDistance = 0.0f;
	Bool m_useTargetChooser = FALSE;
	WeaponObjectFilter m_chooserFilter;
	Bool m_randomPositionOnOverflow = FALSE;
	/// CustomSageEngine (rules 4, E133 12-01, BTN-2's logic half: 6F69C0, E1) Options' FLEE_STRAIGHT_AHEAD (bit 0; the importer's
	/// RA3FleeStraightAhead): its way out ends where its line leaves the playable area (CSE_RA3_SWEEP_PATHLINE_OLD)
	Bool m_ra3FleeStraightAhead = FALSE;
	/// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE: R48B-4; 4319A0's offsets E2) MinRadius (+20), DivingFloor (+36),
	/// TargetJitterOffset (+44): the importer's RA3MinRadius / RA3DivingFloor / RA3JitterOffset, read only under
	/// CSE_RA3_STRAFE_DIVE_OLD unset
	Real m_ra3MinRadius = 0.0f;
	Real m_ra3DivingFloor = 0.0f;
	Real m_ra3JitterOffset = 0.0f;
	/// CustomSageEngine (rules 4, E236 12-12, the third cycle's L5 9-5 STRAFE_NOIDLE: R50-18 = R50D-36) Options' CANNOT_IDLE (bit 3; the importer's
	/// RA3CannotIdle): the command "stop" not taken (ra3IgnoresIdle; read only under CSE_RA3_STRAFE_NOIDLE_OLD unset)
	Bool m_ra3CannotIdle = FALSE;
	Bool m_ra3IntoTallBuildings = FALSE;		///< Options' DO_NOT_AVOID_TALLBUILDING (bit 2)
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
	/// (rules 4, E133 12-01, BTN-2's logic half: Rec_store48 740DF0 / 6F69C0, E1; CSE_RA3_SWEEP_PATHLINE_OLD) from: where an OCL's
	/// object sent at its point was made (MOVE_USES_STRAFE_UPDATE: the Surveillance Sweep's start): made by the two-place path
	/// line (s_ra3PathLineMade) with FLEE_STRAIGHT_AHEAD, its way out ends where the line from there through its point leaves
	/// the playable area (ra3ClipRayToPlayable(a = from, b = aim)), and it is taken away there; else (a squad's planes, one made as before) as before
	virtual void strafe(const Coord3D &center, const Coord3D &aim, Real dirX, Real dirY, Real height, Int index, const Coord3D *from = nullptr);
	/// CustomSageEngine (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.4; W3DTerrainLogic +0x44 85BC70, 5C61A0, E1 + E2) where
	/// the ray from b away from a leaves the playable area (the union of the map's boundaries x 10, 5C61A0):
	/// b strictly inside it, else FALSE; single
	/// precision in the original's order (the top, the right, the bottom, the left: the first that hits), on the edge (not
	/// pushed out), z the ground there; FALSE: none
	static Bool ra3ClipRayToPlayable(Coord3D *out, const Coord3D &a, const Coord3D &b);
	/// (rules 4, E133 12-01) TRUE while OCLSpecialPower::ra3DoSpecialPowerAtPoints makes the path line's objects (only under rules
	/// 4, CSE_RA3_SWEEP_PATHLINE_OLD not 1): strafe gives them their way out's end
	static Bool s_ra3PathLineMade;
	/// CustomSageEngine (rules 4, E212 12-08, 9-5) a Red Alert 3 game of rules 4 with CSE_RA3_STRAFE_DIVE_OLD (the original's states 2 to 4:
	/// 799CC0 / 710E30 / 710F00) / CSE_RA3_STRAFE_CHOOSER_OLD (the seed's choice: 78A630 / 77D440) not 1
	static Bool ra3DiveOn();
	static Bool ra3ChooserOn();
	/// CustomSageEngine (rules 4, E236 12-12, L5 9-5 STRAFE_NOIDLE: 721AD0, E2) the AI's command "stop" (AICMD_IDLE) is not done for obj: a Red
	/// Alert 3 game of rules 4, CSE_RA3_STRAFE_NOIDLE_OLD not 1, obj with this module and CANNOT_IDLE (the Final Squadron's planes)
	static Bool ra3IgnoresIdle(const Object *obj);
	/// CustomSageEngine (rules 4, E259 12-14, the fourth cycle's no. 9 STRAFE_SQUAD: R51-74 = R51TE-1..-3, E3) a Red Alert 3 game of rules 4 with
	/// CSE_RA3_STRAFE_SQUAD_OLD not 1: a squad made in one place in the original's formation (ObjectCreationList's StrafeAreaSquad)
	static Bool ra3SquadOn();
	/// (E259, STRAFE_SQUAD: R51TE-3, E3: the steps 1.667, 3.333 ... 13.333 from the eighth, the first in the frame it was made) a squad's
	/// plane: each update's step min(n / 8, 1) of its speed, n its steps with this one
	void ra3SquadStart() { m_ra3Steps = 0; }
	/// CustomSageEngine (rules 4, E270 12-16, the fifth cycle's no. 6 "the Final Squadron and the wrecks": R52-26 = R52B-2 / -4, r52_result_B 1-2 /
	/// 1-3; 7AF3C0 / 740DF0 / 691690 E2, 693A00 / 68DC60 E1, t51e's ten planes 10 / 10 by that code's rule, E3) under STRAFE_SQUAD's new
	/// way, each with its own switch not 1. CSE_RA3_STRAFE_INTER_WORLD_OLD: InterOffset in the world's axes, not turned by the way, added to
	/// the making point and to the entry point; the planes' z the making point's ground + Height. CSE_RA3_STRAFE_CLAIM_OLD: a plane's
	/// entry point is the units' own move-end pick (RA3Pathfinder::ra3AirGoalSpread: the cell of 20, the laps from +x, other aircraft's
	/// claims counting: another squad's planes, aircraft stopped there) and claimed, not the fit's formula of E259
	static Bool ra3SquadWorldOn();
	static Bool ra3SquadClaimOn();
	/// (E270 12-16, PP_SECONDARY: R52B-3) TRUE while OCLSpecialPower makes its OCL from the offset start (OCLSpecialPower::ra3OffsetStart;
	/// only under rules 4, CSE_RA3_PP_SECONDARY_OLD not 1): the OCL's primary place is where its objects are made, the secondary the target
	static Bool s_ra3SecondaryMade;

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	/// 1.12's: +132, 1 to 5 (INTO_IT); NOT_OWN: not sent yet, or moved by updateOld; GONE: nothing more to do; HITS_IT: its order 60
	enum Flight { NOT_OWN, COMING, OVER_IT, CLIMBING, LEAVING, GONE, INTO_IT, HITS_IT };
	static Bool ownFlight();
	static Bool waitsAwake();
	RA3Weapon *ownWeapon();
	void comes();
	void strafes();
	void shoot();
	void climbs();
	void leaves();
	void fliesInto();
	void hits();
	ObjectID m_into = INVALID_ID;	///< the tall building at its point
	Int m_flight = NOT_OWN;
	Coord3D m_shotAt;			///< where its weapon was told to fire
	Weapon *m_weapon = nullptr;

	// RA3StrafeAreaUpdateOld.inl
	void strafeOld(const Coord3D &center, const Coord3D &aim, Real dirX, Real dirY, Real height, Int index, const Coord3D *from);
	UpdateSleepTime updateOld();
	enum Phase { IDLE, APPROACHING, ATTACKED, FLEEING, DONE };
	void attack();
	/// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE) the original's states 2, 3 and 4 (799CC0, 710E30, 710F00), after Phase's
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
	Real m_ra3Height;        ///< (E212) its preferred height in states 2 / 3 (the old way)
	Bool m_ra3Fired;         ///< (E212) its weapon fired in state 2 (the old way: once)
	Bool m_ra3FirePending;   ///< (rules 4, E247 12-13, STRAFE_FIRE_FRAME) handed in state 2: fired at the start of its next update
	Int m_ra3Steps = 8;      ///< (rules 4, E259 12-14, STRAFE_SQUAD) its steps so far (a squad's from 0: ra3SquadStart; 8 and more: its speed)
};

