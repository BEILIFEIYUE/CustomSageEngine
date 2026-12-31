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

// RA3PushGame.h -- CustomSageEngine (rules 4, M3): Red Alert 3's pushing in the engine (the algorithm: GameLogic/RA3Push.h).
// IDA round 17 (17.1.1, 17.1.2, 17.1.4; our checks 1-4 and 8 of its results, the project doc of them).
//
// On with the physics' push part (CustomSageRules::physicsPart(PHYS_PUSH, obj): CSE_RULES_ON=physics). A collision of
// such an object goes first to onCollide here (PhysicsBehavior::onCollide), the original's chain 7B78D0 (the AI's
// collision interface) -> 796AA0 -> 76CEB0 (classify) -> 786210.
//
// Item 1: the disturbance. A moving unit that is no infantryman, bumping into a moving infantryman (the classifier not 0
// or 1) writes into the infantryman's queue (AI+340, AIUpdateInterface::getRA3Disturbances; 76D230 with the bumper as
// the source). The infantryman's own step reads the queue (RA3MoverStep::move, 7559A0).
//
// Item 2: the rest of 786210 (our check 3 of the round's results: its jump table and constants from the original's
// code). Every collision of such an object with another that has an AI is handled here: no Generals blocking
// (processCollision, calculateMaxBlockedSpeed), no spring (pushApart), and the object is not steered by ORCA. By how the
// other lies (classify): a detour round it (76F200: a free point on its path and a way round the other to it, spliced in;
// none: a pause and the path made again), a pause of 15 or 7 frames (73B040), or, following it, the locomotor's speed cap (Loc36:
// Locomotor::setRA3SpeedCap) at its speed (x 0.9 when not faster than it); aircraft against aircraft only that cap (x 0.8,
// 76CCC0). The counts and flags are the AI's (RA3PushState); the AI's move update counts the blocked frames and holds a
// pausing unit (beforeStep, 7DCFD0's start); the AI's update counts the pause and the cap down (aiUpdateAfter, 7D9F10). Against an immobile object (a building) or one without an AI: Generals' bounce
// (17.1.2.4 is not closed).
//
// Test switches (single player; read once): CSE_RA3_PUSH_OFF=1: the push part off (physics on: the M2 movement alone);
// CSE_RA3_PUSH_LOG=1 (or an ObjectID): every write, consume and response ("[push] ...");
// CSE_RA3_STALL_IGNORE_OFF=1: no pass-through of ours after a pause with no way round (RA3PushGame.cpp repath; the push
// package P-C: none by default in rules 4, CSE_RA3_STALL_IGNORE_OLD=1 back).
// M3 commit C (IDA round 19 A's corrections; each =1: as before): CSE_RA3_AHEAD_EXCEPT_OLD (classes 5 / 6 count the other
// in the ahead check and 76F200),
// CSE_RA3_IGNORE_CULL_OLD (the ignore entries end by time alone), CSE_RA3_BLOCKMARK_OLD (73B040 leaves AI+0x190, giving
// up leaves AI+0x43A), CSE_RA3_STORED_GATE_OLD (AIUpdate.cpp: the stored command given back at once),
// CSE_RA3_AIUPD_ORDER_OLD (both parts of the AI update's before the machine: the countdowns a frame early).
// M3 commit D (IDA round 20 A's construction items, round 21 B's corrections; items 2, 7 and 8 from rules 3 on:
// rules3Up; each =1: as before): CSE_RA3_STILLMOVING_OLD (755BD0 as Generals' isMoving), CSE_RA3_STILLMOVING_REPLAN_OLD
// (755BD0 as round 20 read it: true also while a path is asked for), CSE_RA3_PATHENTER_RESET_OLD (a new path leaves
// AI+0x190 / 0x43A), CSE_RA3_PATHPRIO_OLD (the kinds instead of PathPriority), CSE_RA3_FORMPRIO_OFF (6EF7A0's step 1:
// AI+324 all 0), CSE_RA3_NEWCMD_CLEAR_OLD (AIUpdate.cpp: an
// ability's button leaves a stored command).
// M3 commit D2 (items 6 and 7, round 21 B D-4): CSE_RA3_GOALCLAIM_EARLY_OLD=1 (AIUpdate.cpp: the goal claimed when the
// pathfinder's queue reaches the unit, not as it asks: as before); CSE_RA3_GOAL_ADJUST_OLD (1, the default: Generals'
// spiral; 0: 6ACF10's 3 x 3, which fails test12 H / B windows); CSE_RA3_FOOTPRINT_YIELD_ON=1 (item 7, off by default:
// the footprint give-way instead of ra3ForwardYield, from rules 3 on; it loses test11 S2's step-aside);
// CSE_RA3_FOOTPRINT_YIELD_ANYPATH=1 (a test, with _ON): every new path scanned.
// Push E rewrite 3 + IDA round 28 A section 6 (e4_r28; rules 4 on Red Alert 3's 20-unit cells: RA3Pathfinder::ra3E1R4 and
// ra3Grid20On; each =1: as before): CSE_RA3_DETOUR76F_OLD (76F200 as round 28 reads it: the point along the path or its end,
// the type-10 way round, the splice, 6B0AE0's optimizer, the scan), CSE_RA3_AVOIDREC_OLD (76F100's
// record: 30 AI updates, no older one of the ID taken out); CSE_RA3_PAUSE_EARLYEND_OLD (7D9F10's early
// end by 69D240, ra3CanStandAt); CSE_RA3_CONTACT_BOUND_OLD (the contact manager's
// reach, as the trace's model has it: PartitionManager.cpp, contactBound).
// AI+0x1A9 (round 28 A 6.3) is RA3PushState::gaveUp as before (M3 commit C): no change.
// Also (e4_r28; each =1: as before): CSE_RA3_CONTACT_BOUND_OLD (6.6: the contact bound, RA3Push::contactBound, called by
// PartitionManager.cpp), CSE_RA3_WATERDEPTH_OLD, CSE_RA3_CORRIDOR_OLD and CSE_RA3_LINE_MOVING_OLD (AIPathfind.cpp: 6891F0's
// water depths, 693C20's corridor term, round 28 B 8.8's req+56).
//
// CSE_RA3_PUSH_FILTERS_OLD: 7B78D0's and 796AA0's other tests (passes). CSE_RA3_STAND_TEST_OLD: 69D240 for what is beside, and on
// bridges. CSE_RA3_DETOUR_SEARCH_OLD: the way round searched for as before (RA3Pathfinder::ra3DetourPath).
//
// Not mapped, or mapped to the nearest the engine has (each in RA3PushGame.cpp where it is used): 7B78D0's rider cases beyond
// Generals' own; 75CE20 (with 2) taken as "can crush"; the priorities (template
// +20 -> +300 = PathPriority, +100 moving to a rally point: M3 commit D, priorityOrder), 6EF7A0 in its order (beatsMe;
// its AI+0x144 = RA3PushState::formationPrio, the slot's row r: rows + 1 - r); 755BD0 as RA3Push::stillMoving;
// AI+0x1A9 cleared at each AI update's start (7D9F99, round 18). Object+288 is the bounding circle's radius.

#pragma once

#include "Lib/BaseType.h"

class Object;
struct RA3PushVec;

namespace RA3Push
{

/// the push part is on for this object: physicsPart(PHYS_PUSH) and not CSE_RA3_PUSH_OFF=1
Bool active( const Object *obj );

/// PhysicsBehavior::onCollide's Red Alert 3 response (7B78D0 -> 796AA0 -> 76CEB0 -> 786210) to obj bumping into other.
/// TRUE: it was handled (no Generals response follows); FALSE: Generals' (item 1: all but the disturbance)
Bool onCollide( Object *obj, Object *other );

/// 76CEB0: how other lies to obj (0: no response; 1: other stands; 2 head-on; 3 ahead across; 4 ahead going away (obj
/// follows it); 5 beside and toward; 6 beside across; 7 beside going away; 8-10 behind)
Int classify( const Object *obj, const Object *other );

/// CSE_RA3_PUSH_LOG: 1 every object, an ObjectID that one
Bool logs( const Object *obj );

/// a consume's log line (RA3Mover::step)
void logConsume( const Object *obj, size_t before, size_t after, const RA3PushVec &out );

/// (IDA round 28 A 6.6, e4_r28) rules 4: a and b meet by Red Alert 3's contact manager though their shapes do not (each
/// one's shape by its velocity swept a step back and a step ahead; RA3PushGame.cpp). CSE_RA3_CONTACT_BOUND_OLD=1: never
Bool contactBound( Object *a, Object *b );

/// its current locomotor's speed (+56), a frame's way: 6FBE70, 6FCEC0; 0 without an AI or a locomotor. For the contacts, after all
/// have moved: what a pausing unit kept (RA3Mover::keepsPausedSpeed), 0 for one that has no goal any more
Real locomotorSpeed( const Object *obj );
/// 777A40: how fast it can go as it is now (damaged, behind another)
Real speedNow( const Object *obj );

/// 7DCFD0's start (E1), before anything of the move, whatever its goal and whether it can move at all: the blocked frames counted (a mark: one more,
/// none: 0). CSE_RA3_BLOCK_COUNT_OLD=1: by beforeStep, on a path only: one that has stopped stays blocked for the others
void countBlocked( Object *obj );
/// in AIUpdateInterface::doRA3MoverStep before the step. FALSE: it pauses (status 53: the step is not taken this frame). *blocked: AI+400 > 0
Bool beforeStep( Object *obj, Bool *blocked );
/// (M3 commit C) 7D9F10's first part (aiupd.c 391-392), in AIUpdateInterface::update before the order chain, the stored
/// command and the machine: AI+0x1A9 cleared, the ignore table culled (7560C0)
void aiUpdateBefore( Object *obj );
/// 7D9F10's part after the machine and the move (aiupd.c 466-491; AIUpdateInterface::update after doLocomotor): the pause
/// (73B040) counted down, ended early when the point a footprint ahead on the path is free (6EF670, 69D240); the cap
/// behind another (AI+0x1A8) counted down and let go with that point free
void aiUpdateAfter( Object *obj );
/// CSE_RA3_AIUPD_ORDER_OLD=1: both parts just before the machine, as before M3 commit C
Bool aiUpdateOrderOld();

/// (M3 commit D, IDA round 20 A item 2, round 21 B D-1) 755BD0: "still moving" (lv1: every caller in the round-20 export
/// passes 0). FALSE when disabled, or while a path is asked for; else AI+1081 (onPathFlag, with a path), or not idle with
/// a locomotor goal (AI+548) that is not the angle when lv1, nor the path's goal without AI+1081 (where our mover sets
/// it). CSE_RA3_STILLMOVING_OLD=1, or before rules 3 (rules3Up): Generals' isMoving(). CSE_RA3_STILLMOVING_REPLAN_OLD=1:
/// round 20's reading (no path-request test; the path's goal counts without AI+1081)
Bool stillMoving( const Object *obj, Bool lv1 = FALSE );
/// (M3 commit D, items 2 and 3) 76D470: the path following starts (a new path handed to the mover): AI+1081 set,
/// AI+0x190 and AI+0x43A cleared (CSE_RA3_PATHENTER_RESET_OLD=1: not cleared)
void onPathEnter( Object *obj );
/// (M3 commit D, items 2 and 5) 6D9320: the move ended (friend_endingMove, onMoveStateExit): AI+1081 and AI+324 cleared
void onMoveEnd( Object *obj );
/// (M3 commit D, item 5) 6D92E0: AI+324, the formation slot priority (54E780 as a formation is assigned; round 21 B
/// 21.5.4: rows + 1 - r for the slot's row r). CSE_RA3_FORMPRIO_OFF=1: 0
void setFormationPriority( Object *obj, Int prio );
/// (M3 commit D, the user's decision of 2026-11-05) items 2, 7 and 8 (755BD0, the footprint give-way, a button dropping
/// a stored command) hold from rules 3 on, not only with the push: Red Alert 3's rule set and rules version 3 or later
/// (CustomSageRules::version). Rules 2 stays as it was
Bool rules3Up( const Object *obj );
/// (push E change 1, IDA round 24 A: 6EF770) a unit's path priority (the template's PathPriority, +100 with
/// IS_MOVING_TO_RALLY_POINT): the file's priorityValue
Int pathPriority( const Object *obj );
/// (push E change 1, round 24 A: 6DD350 -> 68C030) it stands at its goal cell (its pathfinding goal cell is its cell)
Bool standsAtGoal( const Object *obj );
/// (M3 commit D2, IDA round 21 B D-4) the goal adjust is 6ACF10's (RA3Pathfinder::adjustGoalRA3, 3 x 3 cells) for this
/// object: the push part on and not CSE_RA3_GOAL_ADJUST_OLD=1 (=0: the 3 x 3; unset: the default, RA3PushGame.cpp)
Bool goalAdjust3x3( const Object *obj );
/// (rules 4, IDA round 23 23.2.4) the goal adjust is the original's as round 23 reads it (RA3Pathfinder::adjustGoalRA3v23:
/// 6ACF10 with 69FCF0's test; RA3Pathfinder::adjustGoalNearestRA3: 690F20, first where the original's 817C90 has it) for this
/// object: Red Alert 3's rule set with rules 4's physics or state machine on, and not CSE_RA3_GOAL_ADJUST23_OLD=1. It
/// comes before D-4 (goalAdjust3x3) and Generals' spiral
Bool goalAdjust23( const Object *obj );
/// (6114D0, 690F20) 85's enter and requestPath scan first for the nearest place;
/// CSE_RA3_GOAL_ADJUST23_NEAREST_OLD=1: 6ACF10 alone
Bool goalAdjust23Nearest();

/// (rules 4, IDA round 23 23.2.3) 75CE20(obj, other, 2): obj may crush other, where the goal test (69FCF0), the collision's
/// classifier (76CEB0) and its response (796AA0) ask it: the levels (with ExtraCrushLevels) obj's above other's, other not
/// contained, obj on its path or a quick path to other, other obj's enemy. Not Red Alert 3's rule set, or
/// CSE_RA3_EXTRACRUSH_OLD=1: Generals' canCrushOrSquish (squishToo: TEST_CRUSH_OR_SQUISH, else TEST_CRUSH_ONLY), as before
Bool crushes( const Object *obj, const Object *other, Bool squishToo );

/// (e9_stand; IDA round 29 B 29.2.1 (5), round 30 B 30.3.3) 6EF7A0 (this = other's AI, a2 = me): other beats me on a tie of
/// path priorities (690680's gate asks it as beatsMe(me, U): "I beat U")
Bool beatsMe( const Object *other, const Object *me );
/// (e9_stand; round 29 B 29.2.1 (4)) 777A40: its top speed within its speed cap (Loc36); 0 without a locomotor
Real arrivalSpeed( const Object *obj );
/// (e9_stand; round 30 A / B 30.3.2) 6EFAC0 (AI vt+632, "moving"): a locomotor, its goal the path's (AI+548 1 / 4), a path
/// not run out. A unit not moving (and able to go on the ground: canMoveOnGround) holds a position claim (6B1C90)
Bool movingOnPath( const Object *obj );
/// (the push package P-C, POSCLAIM; the coordinator 11-18) rules 4 unless CSE_RA3_POSCLAIM_OLD=1: movingOnPath is onSpecialNode,
/// a unit's position claim where its move step left it (claimPos), none at a special node (the pathfinder's ra3UnitsInCell)
Bool posClaimOn();
/// (the push package P-C, CLAIM_OBST) rules 4 unless CSE_RA3_CLAIM_OBST_OLD=1: stillMoving6883's AI+1136 exception
Bool claimObstOn();
/// (the push package P-C; r32 B R32-12 1) 6EFAC0 as read again: a special node at or after its path's cursor
Bool onSpecialNode( const Object *obj );
/// (the push package P-C, POSCLAIM; 6B1C90 after 777DC0) where obj's position claim is: the mover's pose of this frame's
/// step, else its position
void claimPos( const Object *obj, Coord3D &out );
/// (the push package P-C, CLAIM_OBST; r31 M1_p2 7-b, R34-42) 6883B0 for me: stillMoving(u) and u not the unit I am getting
/// round (AI+1136) unless it is my ignored obstacle (CSE_RA3_CLAIM_OBST_OLD=1: stillMoving(u))
Bool stillMoving6883( const Object *me, const Object *u );
/// (e9_stand; round 29 B 29.2.2 (4), 30.3.4) 6EFC10 (AI vt+628): not only the air's surfaces (AI+528 != 8), a locomotor,
/// not HELD (the locomotor template's +8 bit 3: not mapped)
Bool canMoveOnGround( const Object *obj );

/// a move on a path or a path follow ended (AIMoveToState, AIMoveOutOfTheWayState, AIFollowPathState onExit): the speed
/// cap goes (802FD0, the onExit of UnitAIMoveOnPathState 86; 80BA70, of AIFollowPathState: round 17's state_defs.tsv, E2),
/// (AI+0x1A9: each AI update clears it, aiUpdate)
void onMoveStateExit( Object *obj );
/// (6D9520, vtable +524: its state's +40, E2) of a unit's states only the attack move's (33, UnitAIAttackMoveToGoalState) answers that it attacks:
/// a plain attack's (10, 11), a stance's or a guard's do not, nor an aircraft's 33
Bool attacksOnItsWay( const Object *obj );
/// (716660, E1) whom it attacks (6FC780), when it is attacking so
Object *victimOnItsWay( const Object *obj );
/// (802FD0) a move's end leaves what else there is alone. CSE_RA3_MOVEEXIT_STEPS_OLD=1: not
Bool moveExitSteps();
/// (80BA70, E1) a path followed ended: AI+1084 is 0 again, whoever refused to give way
void onFollowPathExit( Object *obj );

}
