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

// RA3Mover.h -- CustomSageEngine (rules 4): the mover of a Red Alert 3 ground unit (the rules 4 design, the project doc of that
// name, 5.1): one per unit, hung on its AIUpdateInterface. It follows its path as the original does
// (GameLogic/RA3MoverPath.h: the curve, the samples, the cursor, the step).
//
// M2: with the physics' mover part on (CustomSageRules::physicsPart(PHYS_MOVER, obj): CSE_RULES_ON=physics on one machine)
// and a locomotor of the first batch (Red Alert 3's TWO_LEGS, FOUR_WHEELS, HOVER, TREADS, SHIP; WINGS and the others keep
// the old mover: handles()) a move on a path is this mover's (AIUpdateInterface::doLocomotor -> Locomotor::
// locoUpdate_ra3Mover -> step), a new path becomes its curve (Locomotor::ra3NewPath -> newPath), and PhysicsBehavior::
// update puts the object where the step left it (takePose: the locomotor's matrix, S1, which 7D7BA0's end puts on the
// object). Not saved (no Snapshot yet: a loaded game would start each mover anew); nothing of it in a CRC of its own.
//
// Test switches (single player; read once):
//   CSE_RA3_MOVER_LOG=1|<object id>   each step of each mover (or of one): pose, speed, braking, model conditions
//   CSE_RA3_MOVER_OFF=1               physics without this mover (the old one moves them), to tell its changes apart
//   CSE_RA3_MOVER_BLOCKED=turn        7D7BA0's blocked step (turn toward the goal, no move) on Zero Hour's blocked flag;
//                                     without it being blocked only holds the speed down (nothing pushes before M3)
//   CSE_RA3_MOVER_POSE=S2             the object goes to the point a step further on (Object+552) instead of the pose
//   CSE_RA3_MOVER_TANGENT=segment     its facing follows the segment's direction (the round-15 harness), not 7159F0
//   CSE_RA3_MOVER_TESTPATH=x,y;x,y..  the first path of the first mover (CSE_RA3_MOVER_TESTOBJ=<id>: of that one) is
//                                     this polyline (offsets from where it is), without a curve, for good (the round-15
//                                     hammer sample)

#pragma once

#include "Common/GameMemory.h"
#include "GameLogic/RA3MoverPath.h"

class Object;
class Path;
class PathNode;
class RA3Locomotor;

/// the world as the game answers a mover's path. M2: the random turning radius scale from the logic stream (its draw
/// is the original's: one when hi > lo, else hi); open ground otherwise (the pathfinder's answers come later)
class RA3MoverGameEnv : public RA3MoverEnv
{
public:
	virtual double randomTurnRadiusScale(float lo, float hi) override;
	virtual bool isPassable(const RA3MoverVec &p, int layer, int surfaceMask) override;
	virtual bool isLineClear(const RA3MoverVec &from, const RA3MoverVec &to, int layer, int surfaceMask, bool flag) override;
	/// (the four-switch package B) the step's object's AI: its path's cursor (AIUpdateInterface::ra3PathStepped)
	virtual void pathStepped(float speed) override;
	virtual bool boundaryHit(const RA3MoverVec &p) override;	///< 690470: a cliff's cell
	virtual int specialNodeKind(int special) override;	///< 864240, +96: the type of that waypoint
	Object *m_obj = nullptr;
};

class RA3Mover : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3Mover, "RA3Mover" );

public:
	RA3Mover();

	RA3MoverPath &getPath() { return m_path; }
	const RA3MoverPath &getPath() const { return m_path; }
	/// (7D9670 writes the locomotor's speed, +56, before each step: 7D7BA0) at that speed from the next step on, a first step too
	void ra3GoesAt( Real speed, UnsignedInt frame );
	RA3MoverLoco &getLoco() { return m_loco; }
	const RA3MoverLoco &getLoco() const { return m_loco; }

	/// a path from the pathfinder: its optimized nodes (position, layer) as the straight polyline, from where obj is
	/// (when given), no cursor yet
	void setPath( Path *path, const Object *obj = nullptr );

	/// the curve build's parameters from the object and its locomotor (its RA3* values as Red Alert 3's data holds them):
	/// speed the mover's own (Locomotor+56: fast above a quarter of its top speed), reversing it moves backwards. The
	/// original's turning radii are also scaled by the object's attribute modifier 33 (6FAC70 / 6FACD0)
	static void fillCurveParams( const Object *obj, const RA3Locomotor *loco, Real speed, Bool reversing, RA3CurveParams &out );

	/// does the new mover move this object (physics' mover part on for it, its locomotor of the first batch)
	static Bool handles( const Object *obj, const RA3Locomotor *loco );
	/// (rules 4, S-E1 = r26 D W-1) a winged one on the new mover: a Red Alert 3 game of rules 4 (RA3Pathfinder::ra3Rules4Game),
	/// the native aircraft path (a SageMachine of an aircraft mode, F10), in the air; CSE_RA3_WINGS_MOVER_OLD=1: never
	/// (Zero Hour's physics, as before)
	static Bool wingsOn( const Object *obj );
	/// (rules 4, S-E2c) a winged one in the air (wingsOn, a WINGS locomotor) keeps its speed where Zero Hour's physics and
	/// this mover hand it over (holdStep, step, PF-05 in PhysicsBehavior); CSE_RA3_WING_SPEEDCARRY_OLD=1: never
	static Bool wingSpeedCarry( const Object *obj );
	/// CustomSageEngine (rules 4, E181 12-06, the aircraft move package: claude_docs/pkg_air_1206.md; r47_result_C (continued) 3 (a), E1:
	/// 7DCFD0's path case -> 7D7BA0 -> 79CFA0 for Appearance HOVER, no branch for the air; t47q-a, E3) a HOVER flier on this mover:
	/// its locomotor's Red Alert 3 appearance HOVER with the AIR surface, in the air on the native aircraft path (wingsOn's test).
	/// A Red Alert 3 game of rules 4. CSE_RA3_HOVER_FLY_MOVER_OLD=1: never (Zero Hour's flight, as before)
	static Bool hoverFlyOn( const Object *obj, const RA3Locomotor *loco );
	/// CustomSageEngine (rules 4, Allies playtest #1a; 7DCFD0 -> 7D7BA0 -> 79CFA0 + 78D510 -> 744BA0 -> 6FAF10, E2) non-JetAIUpdate UnitAI
	/// (mode 7) airborne HOVER drone with RA3TakeOffAndLandingSpeed > 0 (BaseRepairDroneLocomotor) on this mover.
	/// CSE_RA3_DRONE_HOVER_MOVER_OLD=1: never
	static Bool droneHoverMoverOn( const Object *obj, const RA3Locomotor *loco );
	/// CustomSageEngine (rules 4, Allies playtest #1b; 73ABC0 / 786C80 / 7D02D0 / 800260, E2) Locomotor+64 bit 0x10 NO_END_BRAKING on WINGS
	/// aircraft except during JetAILandingApproachState (1019). CSE_RA3_WINGS_NO_END_BRAKE_OLD=1: only mode 14 state 54
	static Bool wingsNoEndBrakeOn();
	/// (the aircraft move package; 7D8120's HOVER branch, E1: Locomotor+56 = 0, its +64 bit 1 off; 778800 from it clears +64 bit
	/// 0x2000, R48A 5-3, E2) its speed 0, no end braking, the facing 7159F0 took at its path's first node dropped
	void ra3HoverStop();
	/// LOCO_OWN_SPEED (73ABC0, E1): another locomotor of the same set, as at a shore: it goes on with the speed and the marks it was left with itself, or
	/// from standing the first time; only the height goes over (ra3BlendHeightFrom). CSE_RA3_LOCO_OWN_SPEED_OLD=1: with those of the one before
	void ra3ChangeWithinSet( const RA3Locomotor *before, const RA3Locomotor *now );
	/// SLOW_MARK (7D8120, E1; every locomotor's, each frame it stands): it brakes for nothing, and it has not been at speed on this way (+160), so that a
	/// short one shows no slowing down. CSE_RA3_SLOW_MARK_OLD=1: once at speed, always
	/// STAND_LOOK (its start): the conditions of its move (TURN_*, ACCELERATE, DECELERATE, WALKING) go too, but not while it is MOVING.
	/// circles: circleStep shows its own. CSE_RA3_STAND_LOOK_OLD=1: they stay in the mover till its next step
	void ra3Stands( Object *obj, Bool circles );
	/// (the aircraft move package; 6FAA30, R48A 5-3, E2: called by 86's enter 8136B0 and AIInternalMoveTo's 817C90, it clears +64
	/// bit 0x2000 and +192) a HOVER flier's move state starts (RA3MoveToGoalOnPathState / AIInternalMoveToState::onEnter, with
	/// Locomotor::startMove): its h0 dropped from the frame after its path came in (R48T-10, E3)
	/// START_FACING (E1): at once, whoever it is: 801F90 (85) answers in the frame its path is there, so 86 begins in it; the frame's wait of the
	/// recording was 82B930's (an attack's 85), which always answers a frame later (RA3FsmTable.cpp). CSE_RA3_START_FACING_OLD=1: as above, and an
	/// attack's 85 answers at once
	static void ra3StartMove( Object *obj );
	static Bool startFacingNew();
	void ra3H0Renew() { m_h0Renew = TRUE; }
	/// CustomSageEngine (rules 4, E197 12-07, the miner's facing 8e: DG6-8; R48A-19, E2 + E1: 6FAA30's and 778800's clears of Loc64 0x2000 are
	/// every locomotor's) every unit with a mover, not only the HOVER fliers: ra3StartMove marks its h0 to be dropped (step: from the frame
	/// after its path came in), the arrival drops it (ra3H0Drop). A Red Alert 3 game of rules 4. CSE_RA3_MOVER_H0_CLEAR_OLD=1: only the
	/// HOVER fliers (hoverFlyOn), as before
	static Bool h0ClearOn( const Object *obj );
	/// CustomSageEngine (rules 4, E265 12-16, the fifth cycle's no. 1: H0_CLEAR_NOW; R52TA-19, E2: 86's enter 8136B0 -> 6FAA30 clears Loc64 0x2000
	/// in the frame the move starts, before its step; E3, t52a: 85 -> 86 in one frame on 10 of 10 straight paths) a unit that is not a
	/// HOVER flier: ra3StartMove drops its h0 at once (no mark for the step). Under h0ClearOn. CSE_RA3_H0_CLEAR_NOW_OLD=1: marked, dropped
	/// from the frame after its path came in, as before
	static Bool h0ClearNowOn( const Object *obj );
	/// (E197 12-07; 7D8120 -> 778800, E2) the facing 7159F0 took at its path's first node dropped; its speed and braking kept
	void ra3H0Drop() { m_loco.flags &= ~(unsigned)RA3_LOCO_START_ANGLE; }
	/// only with CSE_RA3_VERTICAL_MOVER_OLD=1 or CSE_RA3_DRONE_CARRY_OLD=1 (the original has nothing of it: +56 is the one speed): the speed its next step
	/// starts from, when that step comes within two frames
	void ra3CarrySpeed( Real speed );
	/// (rules 4, S-E1 = r26 D W-5, E1: 7D02D0 + 777DC0 without a path) the hold circle's step: the facing straight at the
	/// target (no turn rate), a straight step at the hold's speed held to [20 a second's frame, the XY distance]; Z as it is.
	/// The speed (r27 C W-2, E1: 743CB0 / 777DC0 / 777A80 / 777B80): the mover's own goes toward want by up (faster) or
	/// down (slower) a step and stops there; up and down both 0: want at once (CSE_RA3_W_HOLDSPEED_OLD=1)
	/// One that stood has a turn rate (79C870: turn is what it turns by)
	void holdStep( Object *obj, const Coord3D &target, Real want, Real up, Real down, const RA3StepParams &turn );
	/// HOLD_BY_STEP (7D02D0's end, E1): its nose at the point, then a winged one's own step to it (7C1C30, 777DC0), at the speed it circles at, no way
	/// left and no braking for that; it shows a turn to the right. CSE_RA3_HOLD_BY_STEP_OLD=1: holdStep
	/// How far it was turned about its own upright (51D960); 0 for one that stood
	Real circleStep( Object *obj, const Coord3D &target, Real want, const RA3StepParams &p );

	/// 7DCFD0's path case where its way leads on through a portal waypoint (E1). CSE_RA3_PORTAL_STEP_OLD=1: as on any other way
	enum PortalStep { PORTAL_NONE, PORTAL_TAKEN, PORTAL_ENDS };	///< none there; it was put on (no other step then); its path ends
	PortalStep portalStep( Object *obj, const RA3Locomotor *loco, Real desired );

	/// a new path (Locomotor::ra3NewPath, or one the mover was not made from): the polyline from where it is, then the
	/// curve (6AD3A0, as 6B20A0 and its kin after a path result)
	void newPath( Object *obj, const RA3Locomotor *loco, Path *path );
	Bool madeFrom( const Path *path ) const;
	/// CustomSageEngine (rules 4, P-D PF-04; RA3Pathfinder::ra3Ring2CurveOn) one chain: the curve written into the pathfinder's path
	/// (Path::ra3TakeCurve). A curved path changed in place (ring 2, 6B1F50) or not seen yet (a loaded game): taken as it
	/// is (no curve again: the original makes one only at a delivery), its cursor the path's
	Bool ra3TakesAsIs( const Path *path ) const;
	void ra3Resync( Path *path );
	/// (P-D PF-04) the path's cursor given to the mover (6B4830's 69D770 after an extend's curve)
	void ra3TakeCursor( Path *path );
	/// (P-D PF-04) its cursor as a node of the path it wrote and the point its step projected (691D70 then 69D770's P);
	/// FALSE: not that path, or changed since
	Bool ra3CursorOnSource( const Path *path, PathNode *&node, Real &t, Coord3D &P ) const;
	const Path *ra3Source() const { return m_source; }

	/// the step on the path this frame (7DCFD0's goal and rest of the way, then 7D7BA0): Locomotor::locoUpdate_ra3Mover.
	/// desiredSpeed: 7DCFD0's (the AI's, held down when blocked); blocked: 7DCFD0's (+400 > 0); turning: the object's
	/// TURN_LEFT / TURN_RIGHT (6FAD50)
	/// point: a place given instead of a path (7DCFD0's cases 2 and 4), extraDistance the whole way left then
	void step( Object *obj, const RA3StepParams &p, Real desiredSpeed, Real extraDistance, Bool blocked, Bool turning,
		const Coord3D *point = nullptr );
	const Coord3D &getGoal() const { return m_goal; }

	/// (715100) the unit has a new locomotor: its speed (+56), its flags (+64) and its slowing (+100, +104) are 0. sameTemplate (796890):
	/// the first of the new set is the first of the old one's template: the speed goes over
	void ra3NewLocomotor( Bool sameTemplate );
	/// (78DE40; 7D7BA0's start) slowed down by what it ran over: no faster than that till then
	void ra3SlowTo( Real speed, UnsignedInt until );
	Real ra3SlowedTo( Real top ) const;	///< (778870)

	/// PhysicsBehavior::update: the pose its step made this frame (its x axis: cos, sin of its facing)
	Bool takePose( UnsignedInt frame, Coord3D *pos, Real *axisX, Real *axisY ) const;
	/// (777DC0, E1) where its step of that frame says it will be after the next: along its path the way of one step on; without a path where it was
	/// before this step (as the original's, so the speed of one that circles or goes straight at a point is the wrong way round). x and y
	Bool ra3StepsNextTo( UnsignedInt frame, Coord3D &next ) const;
	/// it stepped the frame before (and so moved the object then)
	Bool steppedBefore( UnsignedInt frame ) const { return m_stepFrame != 0 && m_stepFrame + 1 == frame; }

	/// (7DCFD0, 7DB200, 7D8120, 777DC0, E1) its locomotor's speed (+56) stays in a frame it takes no step in: as it turns where it stands, waits for
	/// its path or is held. Only one without a goal stops (7D8120), and one that turns before it sets out (7F7530). Not Command & Conquer 3's.
	/// CSE_RA3_SPEED_KEPT_OLD=1: 0 after such a frame, but for the winged ones and a pause
	static Bool keepsSpeed();
	/// 7DB200 -> 7C1330 -> 78D1D0: it was turned where it stands
	void ra3TurnedInPlace( UnsignedInt frame ) { m_turnFrame = frame; }
	Bool turnedLately( UnsignedInt now ) const { return m_turnFrame != 0 && ( m_turnFrame == now || m_turnFrame + 1 == now ); }

	/// (7DCFD0, E1) a unit that pauses (status 53) keeps its locomotor's speed (+56) and goes on from it; with no goal it is 0 (7D8120, E1).
	/// E3: t20p1, t20p2: 1011 frames of two tanks, each contact by it. Not Command & Conquer 3's nor Kane's Wrath's: not read there.
	/// CSE_RA3_PAUSE_KEEP_SPEED_OLD=1: 0 from the second frame it stands, as before
	static Bool keepsPausedSpeed();
	/// it pauses this frame: its speed is kept, if it moved or paused the frame before
	void ra3Paused( UnsignedInt frame );
	Bool pausedOn( UnsignedInt frame ) const { return m_pausedFrame != 0 && m_pausedFrame == frame; }
	Bool pausedBefore( UnsignedInt frame ) const { return m_pausedFrame != 0 && m_pausedFrame + 1 == frame; }


	/// (the test of the shared Locomotor code: locoUpdate_ra3Mover counts its calls of what the old mover also calls)
	enum SharedCall { SHARED_BEHAVIOR_Z = 0, SHARED_SEA_LEVEL, SHARED_SURFACE_REL, SHARED_OVER_WATER, SHARED_COUNT };
	static void countShared( SharedCall which );
	static Int sharedCount( SharedCall which );

private:
	void log( const Object *obj, const char *what, Real remaining, Bool blocked ) const;
	RA3DisturbanceQueue *see( Object *obj, RA3StepObject &o );
	void showGait( Object *obj, Bool wasWalking, Bool wasAccelerating, Bool wasDecelerating ) const;

	RA3MoverPath		m_path;
	RA3MoverLoco		m_loco;
	const Path*			m_source;			///< the pathfinder's path it was made from
	Int							m_sourceNodes;
	Coord3D					m_sourceLast;
	Coord3D					m_goal;				///< this step's goal (7DCFD0: the point desired ahead)
	UnsignedInt			m_stepFrame;	///< the frame of its last step (0: none)
	UnsignedInt			m_pausedFrame = 0;	///< the last frame it paused with its speed kept (0: none)
	UnsignedInt			m_turnFrame = 0;	///< the last frame it was turned where it stands (0: none); shown only
	Bool						m_testPath;		///< CSE_RA3_MOVER_TESTPATH's polyline, kept
	void writeCurve( Path *path );			///< (P-D PF-04) m_path's curve into path
	Int indexOf( const PathNode *node ) const;	///< (P-D PF-04) m_path's node made from it (-1: none)
	std::vector<PathNode *>	m_srcNodes;	///< (P-D PF-04) the path's node of each of m_path's (by its index)
	UnsignedInt			m_srcSerial = 0;	///< (P-D PF-04) Path::ra3Serial as it was taken
	Bool						m_curved = FALSE;	///< (P-D PF-04) m_path is the chain of m_source (the curve written into it)
	Real						m_carrySpeed = -1.0f;	///< (the aircraft move package) ra3CarrySpeed's (-1: none)
	UnsignedInt			m_carryFrame = 0;		///< and the frame it was given
	/// (715100: Locomotor +56, +64, +100, +104, +160, +161, +164, +184, +192) what a locomotor of the set had as the unit left it for another
	struct OwnMotion
	{
		const RA3Locomotor *of = nullptr;
		Real speed = 0.0f, startAngle = 0.0f, slowTo = 0.0f;
		UnsignedInt slowUntil = 0;
		unsigned flags = 0;
		Int turnDir = 0;
		bool reverse = false, slowMove = false, shortLeg = false;
	};
	std::vector<OwnMotion>	m_leftMotions;	///< of the set in use; not saved, as nothing of the mover is
	Bool						m_h0Renew = FALSE;		///< (the aircraft move package) ra3StartMove's: h0 to be dropped
	Real						m_slowTo = 0.0f;			///< (Locomotor+100) ra3SlowTo's
	UnsignedInt			m_slowUntil = 0;		///< (Locomotor+104)
	UnsignedInt			m_pathFrame = 0;		///< the frame its path last came in (newPath)
};
