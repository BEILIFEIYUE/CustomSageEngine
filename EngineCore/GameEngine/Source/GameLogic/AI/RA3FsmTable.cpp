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

// RA3FsmTable.cpp -- CustomSageEngine (rules 4, F0): Red Alert 3's and Uprising's table for SageFsm (GameLogic/SageFsm.h).
//
// F0: the neutral table. Its rows are RA3StateMachine's registrations of today (S3-0): Generals' classes under Red Alert
// 3's numbers, in AIStateMachine's order, with the same success / failure and the same translation to and from Generals'
// AIStateType; so a SageMachine built from it plays exactly as an RA3StateMachine (the F0 check: CSE_RULES_ON=fsm
// CSE_FSM_CRC_OFF=1 on the rules 3 baseline replay, 0 checkpoints different). RA3StateMachine itself stays as it is (the
// rules 2 / 3 machine): the translation below is a copy, compared with it when the table is registered.
//
// Like RA3StateMachine, the machine is built at plain units' AI module (SITE_UNIT) whatever the mode; jets and miners keep
// their own machines (F10 / F11). Each mode has its root (all the neutral one in F0), so the next steps change one mode
// at a time; their native rows take the original's machines from RA3FsmTable.inl (tools/ra3/gen_fsm_table.py: the IDA
// round 15 b2 state tables, and the machines round 17 b1 adds: 803CB0 MoveToGoalStateMachine ...), which also names the
// states in logs and -dumpFsmTables.
//
// F1 (design 4.1 step 1, 3.6): the root states 0 Idle, 42 Busy and 13 Dead are native rows (UnitAIIdleState,
// UnitAIBusyState, UnitAIDeadState of IDA round 15 b2: state_defs_active / state_callbacks, mode 7), with the original's
// success / failure and conditions; and the command table (the stances' idle roots, special power, garrison,
// parachute: the roots those start, still neutral or missing until F5 / F7 / F8 / F9). Where the original's callback is
// not known, or rests on states not native yet, the native class keeps Generals' behaviour inside (the gaps, below at
// each class). CSE_FSM_ONLY=<n>,...: only those root states native, the others neutral.
//
// M3 item 3 (rules 4, IDA round 17 17.1.3, test11): 26 UnitAIMoveOutOfTheWayState native, with its child 803120
// MoveOutOfTheWayStateMachine (8 TimedIdle, 85 GetMoveAwayFromPath, 83 StartMove, 37 RotateToPath, 86 MoveOnPath);
// entered directly by command 48 (AIUpdateInterface::privateMoveAwayFromUnit). CSE_RA3_YIELD_OLD=1: 26 neutral.
//
// F2 part 1 (rules 4, design 4.1 step 2; IDA round 17 17.2.1 / 17.1.3.9, round 18 18.5.3): in mode 7 (UnitAIStateMachine)
// 1 UnitAIMoveToGoalState native, with its child 803CB0 MoveToGoalStateMachine (104 AttemptSkipMove, 83 StartMove, 85
// CreatePath, 37 RotateToPath, 86 MoveOnPath, 87 RotateToAngle; 37 and 86 back to 83 when there is no path or 76F200
// found no way round, status 201). The other modes keep 1 neutral (their original's 1 is another class, or part 2).
// CSE_FSM_ONLY without 1 (and with 803120's 8,85,83,37,86): 1 neutral, as before.
//
// F2 part 2 (round 18 fsm_child.c 8136B0 / 813800 / 7F6940 / 802FD0, E1): 803CB0's 86 is the original's (no Generals move
// inside: it watches the AI's move, never asks for a path itself; no path or not able to move: it goes on, 7FDA00 takes
// it back to 83); 85 moves the claimed destination to the path's end; 803120's 86 runs its update once on entering.
// Then the other move roots of mode 7: 6 / 7 (child 8026D0 FollowPathStateMachine), 2 / 3 (802830
// FollowWaypointPathStateMachine: the next waypoint at random, as the original), 4 / 5 (802830's Exact rows), with the
// original's writes of AI392 (the way on past a path's end). And 803CB0's gaps the evidence covers: 83's reverse flag
// (status 50 NEXT_MOVE_IS_REVERSE), 104 clearing it, 1's cleanup (status 157 RESET_GOAL_POSITION; 6D9320 friend_endingMove).
//
// F2 part 3 (IDA round 19 C 19.6.3 / 19.6.6, fsm19.c, E1): 803CB0's turns native. 87 RotateToAngle turns to the child
// machine's angle (SageChildMachine::getAngle, the original's +84: the root's, copied at 1's enter; ours the AI's facing
// of the move dragged to face), 37 RotateToPath first turns on the spot to its path (ReorientIfTurnTooSharp, SlowTurnRadius
// 0, not WINGS; its speed 0 meanwhile), else on to 86 at once. 802830 Exact's 86 goes to 84, a number that machine has
// not: as 609B20, the machine is left with no state and fails at its next update (SageFsm: SageEmptyState).
// CSE_RA3_ROTATE_ANGLE_OLD=1 / CSE_RA3_ROTATE_PATH_OLD=1 / CSE_RA3_UNDEFINED_STATE_OLD=1: each as before.
//
// F3 (rules 4, IDA round 20 C 20.5: atk20.c E1, the root links E2; round 11 b1 state_defs.tsv E2 for the inline and
// child-of-child machines): in mode 7 (and 3) the attacks native. 10 UnitAIAttackObjectState / 11
// UnitAIForceAttackObjectState / 9 UnitAIAttackPositionState build their child through the main machine's factories
// (the original's vt+0x50 / +0x54 / +0x58: attackChild, by mode): 81FCC0 AttackObjectStateMachine (91 aim, 1 approach,
// 111 / 2040 find a replacement, 8 busy, 86 move), 8203C0 ForceAttackObjectStateMachine (91, 1), 8233C0
// AttackPositionStateMachine (92 aim at the point, 1 approach); 1's own child is 8036B0 MoveToAttackObjectStateMachine
// (83, 85 attack path, 2000 wall, 10, 37, 86, 84), the point's 803970 MoveToAttackPositionStateMachine. No Red Alert 3
// state fires a weapon (20.5.4; IDA round 21 A 21.1, E1: the weapon set fires by itself each frame at the AI's target
// when it is in reach and aimed). Round 21 A's "CHANGE FOR F3" 1-15 and 17 are in (16, the aircraft, is F10). The
// stand-ins, each with a switch: (1) 8036B0: 85's attack spot (7F5160 / 82B560 / 82B7D0) is Generals' attack path
// (requestAttackPath), 2000's wall test (6A01A0 / 7F6760) finds no wall (CSE_RA3_ATTACK_APPROACH_OFF=1: 1's child is
// 803CB0, the plain move to the target's place); (2) 92 is 91 on the machine's point (round 21 A 15, E1) with our weapon
// (601580) and 81C5E0 without its clear line (CSE_RA3_ATTACK_AIMPOS_OFF=1: 92 only waits, 9 never fires); (3) the weapon
// set's per-frame test (759DF0) runs from the roots 10 / 11 / 9, with Generals' weapon code: the turret's target, or the
// current weapon when the body is aimed and it is in range (CSE_RA3_ATTACK_FIRE_OFF=1: nothing fires); (4) firing on
// the move (round 21 A 5 / 10: status 115 MATCH_TARGETS_SPEED, set in 1 while a target that runs away is in reach,
// keeps 1 going and caps the speed to the target's: the template's +314, FinishAttackOnceStarted since F3-2, from the
// weapon) (CSE_RA3_ATTACK_FIREMOVE_OFF=1: 115 read by nobody). CSE_RA3_ATTACK_OLD=1: 10 / 11 / 9 neutral (Generals'
// AIAttackState), as before. F3-2 (IDA round 22 A 22.1.8, E1: the weapon template's +8 is MinimumAttackRange, +314
// FinishAttackOnceStarted; round 21 A read +8 as the range and did not know +314): 6FEA10 (in 7FDD10 and 82B930) is
// "nearer than the minimum range less 5", by the edges' 2D distance (CSE_RA3_ATTACK_MINRANGE_OLD=1: within the range
// less 5 by the centres', as F3-1); 6FED50's "busy" and 81C350 read the weapon's FinishAttackOnceStarted
// (CSE_RA3_ATTACK_FINISHONCE_OLD=1: clear for every weapon, as F3-1).
// F3 old way (5) (2026-11-06, P0-4 rules-4 health check, stances.txt): 1's enter fails for a human player's unit that
// auto-acquired its target and may not chase (Generals' rule, while the stance roots are not native: attackMayNotChase);
// CSE_RA3_ATTACK_HOLD_OLD=1: it goes after it, as before. F3-3 (IDA round 22 A "CHANGE FOR F3-2" 6-15;
// f3e22.c / tgt22.c / aivt22.c, E1): 7F22E0 and 7F2320 are "the target is hidden from us" (7185B0;
// CSE_RA3_ATTACK_STEALTHCOND_OLD=1: Generals' test, as F3-1); 7FDD10's 7FDC60 sets status 157 when the target has moved
// away from the recorded point by more than 40 % of its distance (CSE_RA3_ATTACK_MOVED_OLD=1: 157 tested and taken
// off); 92's weapon is 601580's (CSE_RA3_ATTACK_AIMWEAPON_OLD=1: the current one); 7F22B0 is a region test, never in
// ours (CSE_RA3_ATTACK_REGION_OLD=1: isAbleToAttack); 8202C0's replacement is 4DEBA0's map, empty in ours
// (CSE_RA3_ATTACK_REPLACE_OLD=1: the AI's victim); 2000 / 10 find the blocker of the view and attack it when that is
// quicker than the walk (6A01A0 / 7F6760, 81FB00 / 81FC20; CSE_RA3_ATTACK_WALL_OLD=1: no wall); the AI's target
// (AI+1156) is the command's (order10, an order not from the AI) or written only when it has none (837E90's own), and
// the roots fire at it (CSE_RA3_ATTACK_VICTIM_OLD=1: their goal each frame). Change 14 (7F49C0 clears the AI's target
// and the turrets always) was so already (endAttack); 15 (the AI's virtual slots) constants. All the switches =1: F3-2
// F3-3b (IDA round 22 A changes 12 and 4, f3e22.c E1): 85 looks for 82B930's attack spot first (7F5160, 82B560,
// 82B7D0: CSE_RA3_ATTACK_SPOT_OLD=1: Generals' attack path only) and a point's range is 725950's (the AttackRange less
// 10, from the edge: CSE_RA3_ATTACK_RANGE_OLD=1: Weapon's). Both =1: F3-3
//
// F6 (IDA round 20 C 20.7, fsurvey.c, E1): entering and leaving native in mode 7 (and 3: the same rows): 15 EnterGoal
// (child 802190: 1 MoveToGoal -> 2000 CanEnter), 38 ExitGoal (child 802370: 1 MoveToGoal), 28 MoveToAndEvacuate (child
// 803590: 1 MoveToGoal -> 108 Evacuate). Who is let in and out stays our contain modules' (driven as Generals'
// AIEnterState / AIExitState / AIMoveAndEvacuateState did: stand-ins, see the F6 block). CSE_RA3_ENTER_OLD=1 /
// CSE_RA3_EXIT_OLD=1 / CSE_RA3_MOVE_EVACUATE_OLD=1: that root neutral, as before.
//
// F11 (IDA round 20 C 20.10, fminer.c, E1): the ore miners' loop native (modes 9 / 10, 80FD40 / 810170): 2000
// LocateNode -> 105 DockWithNode (child 801070 DockWithNodeStateMachine) -> 2001 LocateRefinery -> 14 DeliverOre (child
// 800A80 DeliverOreStateMachine) -> 2000, 2002 / 2003 TimedIdle between tries; 2000 the default state. The miners' AI
// (SupplyTruckAIUpdate) is now built here too (SITE_SUPPLY_TRUCK) and its brain stands aside. The original's node and
// refinery docks (their bones 0 / 1 / 2 and the line 1000 + i) are the engine's supply warehouse and centre docks
// (stand-ins, see the F11 block). CSE_RA3_MINER_OLD=1: the miners as before (Generals' machine and the brain).
//
// F10 (IDA round 22 B 22.3, air22.c, E1; claude_docs/r22_results_B.md "conclusions for the work"): the aircraft's machines native.
// RA3JetAIUpdate (all of Red Alert 3's aircraft: modes 1 / 2 / 13 helicopters, 4 / 15 jets and dive bombers, 14 strafing
// runs) is now built here too (SITE_JET): its root has the neutral rows (Generals' states, and RA3JetAIUpdate's own,
// HeliAIStateMachine's, under 3000 + n), and native 0 (+ 7F2540 -> 54), 1 (812610), 10 / 11 / 9 (the aircraft's
// children: 81E420 / 81E720 / 8274F0; 811FC0 / 812120 / 8123D0 / 8124E0 / 81E180; 8118F0), 54 ReturnForLanding (812C30:
// 812610 or 812990), 8 TimedIdle, the helicopters' 1013 / 1010 / 1014 / 1011. The flying itself stays the engine's
// (WINGS and the rest: the locomotors; the landing, the pads and the reloading RA3JetAIUpdate's states, inside the native
// ones). CSE_RA3_AIRCRAFT_OLD=1: the aircraft as before (HeliAIStateMachine); CSE_RA3_AIRCRAFT_MODES=2,4: only those
// modes native. The stand-ins: see the F10 block.
//
// F7 (IDA round 22 B 22.4, spw22.c, E1): 96 UnitAIDoSpecialPowerState native in modes 7 / 3 and the aircraft's: an ability
// (RA3SpecialAbilityUpdate) holds its unit in 96 for its stages (RA3Orders::aiDoSpecialPower = order96, 787EC0: the
// power's id, the target), 96 points the unit's targeting at the target, ends (-> 0) once the ability is done (7EEA00)
// and calls off the ability still going when another command takes the unit (7EEA40 -> 773E10(0, 1)); 7EDA50 -> 0 in
// modes 7 / 3. The ability's own steps stay RA3SpecialAbilityUpdate's. CSE_RA3_SPECIALPOWER96_OLD=1: no 96 row, the
// ability makes its unit busy (42) as before (S3-3).
//
// F4 (IDA round 20 C 20.5.3, E1): the attack-moves native in mode 7 (and 3): 33 AttackMoveToGoal (child 813280: 1
// MoveToGoal, 80DCB0 -> 10 AttackObject -> 1), 34 / 35 AttackMoveFollowWaypointPath (813190: 83 -> 85 -> 86 -> 84, 86's
// 80DCB0 -> 10 -> 83), 59 AttackMoveFollowPathAsTeam (813070, unreached). The 10 inside has the goal type 0 (the owner's
// current victim); the victim comes from RA3TargetRecord (before it Generals' look round), status 153 by index.
// CSE_RA3_ATTACKMOVE_OLD=1: 33 / 34 / 35 neutral and no 59, as before.
//
// F5 (IDA round 20 C, E1): the guard native in mode 7 (and 3): 16 GuardPosition (child 8370C0: 1 MoveToGuardGoal, 0
// GuardIdle, 7FDBF0 -> 10 AttackObject (goal type 0) -> 1, 7FDB60 -> 1, 836700 -> 8 TimedIdle -> 1); 79 GuardArea
// (802BC0, unreached). An idle unit on the GUARD stance goes to 16 (IDLE_CONDS) and fights from there, back to its
// // guard point (16's own place). CSE_RA3_GUARD_OLD=1: 16 neutral and no 79, as before.
//
// F9 (IDA round 20 C, E1): garrisoned native in mode 7 (and 3): 77 Garrisoned (child 8205F0: 0 GarrisonedIdle facing
// out, 8204B0 -> 10 AimFireAtObject -> 0 by its 3 conditions); 15's success and 7F2430 go to 77 (F6: 0). 68 / 81 not
// built (unreached). CSE_RA3_GARRISON_OLD=1: no 77, as before.

#include "PreRTS.h"
#include <list>	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "GameLogic/Module/RA3PropBody.h"
#include "GameLogic/RA3CollectState.h"
#include "GameLogic/SageFsm.h"

#include "Common/RA3Game.h"
#include "Common/SageSettings/SagePathfindSettings.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "GameClient/RA3DrawableExtension.h"
#include "Common/SageAssetManager.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3GroupOrders.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/Squad.h"
#include "GameLogic/RA3TargetScan.h"
#include "Common/PlayerTemplate.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3DeployStyleAIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/RA3StateMachine.h"	// (only to check the copy of its translation)
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3Mover.h"	// (F2 part 3: 37's speed 0, RA3_APP_WINGS)
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3WeaponSounds.h"	// (F3: the attack's end, as AIAttackState's)
#include "GameLogic/Weapon.h"	// (F3: the firing, the ranges)
#include "GameLogic/WeaponSet.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/PartitionManager.h"	// (F3: 7F4650's angle to the target)
#include "Common/ModelState.h"	// (F3: 9's ATTACKING)
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "GameClient/Drawable.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "WWMath/DetMath.h"	// (F2 part 3: 7F7400's atan2)
#include "Common/ActionManager.h"	// (F6: canEnterObject)
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"	// (bridge drop: takesNoDamage)
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/ContainModule.h"	// (F6)
#include "Common/Player.h"	// (F11: the miner's player's gathering manager)
#include "Common/ResourceGatheringManager.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"	// (F11: SupplyTruckAIInterface)
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"	// CustomSageEngine (rules 4, M4: the ore mine's crane)
#include "GameLogic/Module/SupplyCenterDockUpdate.h"	// CustomSageEngine (rules 4, E234 12-12, P1 REFINE_STEP: the refinery's step payment)
#include "GameLogic/Module/RA3JetAIUpdate.h"	// (F10: its own states, the pads)
#include "GameLogic/RA3SpecialPowerTemplate.h"	// (F7: 96's power)
#include "Common/ThingTemplate.h"	// (S-D: getRA3VisionScanMultiplier)
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"	// (rules 4, R40D-5) 96 holds a toggle's unit too
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"	// (round 24 D (c): mode 12's 2000)
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3AttackAssistResponseBehavior.h"
#include "GameLogic/Module/RA3CombinedInfoModule.h"
#include "Common/PerfStats.h"	// (e14_s56) -perfReport's counts (reads only)
#include "Common/ThingTemplate.h"	// (S-C1) RA3_KIND_CAN_CAPTURE
#include "GameLogic/RA3ShapeTest.h"	// (S-C1) 7F6DB0's distance
#include "GameLogic/Module/RA3ReturnToProducerSpecialPower.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/UpdateModule.h"	// CustomSageEngine (rules 4, E200 12-07, 8b-1 UNIT_LOS_CELL) SlavedUpdateInterface: the cell test's slavers
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Module/RA3GarrisonContain.h"
#include "GameLogic/Module/RA3TransportContain.h"
#include "Common/RA3Player.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/Module/RA3ActiveBody.h"

#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>	// CustomSageEngine (rules 4, S-F SM-16): strcmp

#include "RA3FsmTable.inl"

namespace
{

const StateID GENERALS_ONLY_BASE = RA3States::GENERALS_ONLY_BASE;	///< + AIStateType: a Generals state Red Alert 3 has not
const StateID RA3_ONLY_BASE = RA3States::RA3_ONLY_BASE;						///< + the number: a Red Alert 3 state as an AIStateType
const StateID GENERALS_STATES = (StateID)AI_GUARD_RETALIATE + 1;

/// Generals' AIStateType -> Red Alert 3's number (the copy of RA3StateMachine.cpp's FROM_GENERALS)
struct GeneralsToRA3 { Int generals; StateID ra3; };
constexpr GeneralsToRA3 PAIRS[] =
{
	{ AI_IDLE,                                      RA3States::IDLE },
	{ AI_MOVE_TO,                                   RA3States::MOVE_TO },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_TEAM,              RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS,       RA3States::FOLLOW_WAYPOINT_PATH },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT,        RA3States::FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT },
	{ AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT, RA3States::FOLLOW_WAYPOINT_PATH_EXACT },
	{ AI_FOLLOW_PATH,                               RA3States::FOLLOW_PATH },
	{ AI_FOLLOW_EXITPRODUCTION_PATH,                RA3States::FOLLOW_EXITPRODUCTION_PATH },
	{ AI_WAIT,                                      RA3States::WAIT },
	{ AI_ATTACK_POSITION,                           RA3States::ATTACK_POSITION },
	{ AI_ATTACK_OBJECT,                             RA3States::ATTACK_OBJECT },
	{ AI_FORCE_ATTACK_OBJECT,                       RA3States::FORCE_ATTACK_OBJECT },
	{ AI_ATTACK_AND_FOLLOW_OBJECT,                  RA3States::ATTACK_AND_FOLLOW_OBJECT },
	{ AI_DEAD,                                      RA3States::DEAD },
	{ AI_DOCK,                                      RA3States::DOCK },
	{ AI_ENTER,                                     RA3States::ENTER },
	{ AI_GUARD,                                     RA3States::GUARD },
	{ AI_HUNT,                                      GENERALS_ONLY_BASE + AI_HUNT },
	{ AI_WANDER,                                    RA3States::WANDER },
	{ AI_PANIC,                                     RA3States::PANIC },
	{ AI_ATTACK_SQUAD,                              RA3States::ATTACK_SQUAD },
	{ AI_GUARD_TUNNEL_NETWORK,                      RA3States::GUARD_TUNNEL_NETWORK },
	{ AI_GET_REPAIRED,                              GENERALS_ONLY_BASE + AI_GET_REPAIRED },
	{ AI_MOVE_OUT_OF_THE_WAY,                       RA3States::MOVE_OUT_OF_THE_WAY },
	{ AI_MOVE_AND_TIGHTEN,                          RA3States::MOVE_AND_TIGHTEN },
	{ AI_MOVE_AND_EVACUATE,                         RA3States::MOVE_AND_EVACUATE },
	{ AI_MOVE_AND_EVACUATE_AND_EXIT,                RA3States::MOVE_AND_EVACUATE_AND_EXIT },
	{ AI_MOVE_AND_DELETE,                           RA3States::MOVE_AND_DELETE },
	{ AI_ATTACK_AREA,                               RA3States::ATTACK_AREA },
	{ AI_HACK_INTERNET,                             GENERALS_ONLY_BASE + AI_HACK_INTERNET },
	{ AI_ATTACK_MOVE_TO,                            RA3States::ATTACK_MOVE_TO },
	{ AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, RA3States::ATTACKFOLLOW_WAYPOINT_PATH },
	{ AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM,        RA3States::ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM },
	{ AI_FACE_OBJECT,                               RA3States::FACE_OBJECT },
	{ AI_FACE_POSITION,                             RA3States::FACE_POSITION },
	{ AI_RAPPEL_INTO,                               GENERALS_ONLY_BASE + AI_RAPPEL_INTO },
	{ AI_COMBATDROP,                                GENERALS_ONLY_BASE + AI_COMBATDROP },
	{ AI_EXIT,                                      RA3States::EXIT },
	{ AI_PICK_UP_CRATE,                             RA3States::PICK_UP_CRATE },
	{ AI_MOVE_AWAY_FROM_REPULSORS,                  RA3States::MOVE_AWAY_FROM_REPULSORS },
	{ AI_WANDER_IN_PLACE,                           RA3States::WANDER_IN_PLACE },
	{ AI_BUSY,                                      RA3States::BUSY },
	{ AI_EXIT_INSTANTLY,                            GENERALS_ONLY_BASE + AI_EXIT_INSTANTLY },
	{ AI_GUARD_RETALIATE,                           RA3States::GUARD_RETALIATE },
};

struct FromGenerals { StateID ra3[GENERALS_STATES]; Int count[GENERALS_STATES]; };
constexpr FromGenerals buildFromGenerals()
{
	FromGenerals t = {};
	for ( const GeneralsToRA3 &p : PAIRS )
	{
		t.ra3[p.generals] = p.ra3;
		++t.count[p.generals];
	}
	return t;
}
constexpr FromGenerals FROM = buildFromGenerals();
constexpr bool eachOnce()
{
	for ( StateID g = 0; g < GENERALS_STATES; ++g )
		if ( FROM.count[g] != 1 )
			return false;
	return true;
}
static_assert( sizeof(PAIRS) / sizeof(PAIRS[0]) == GENERALS_STATES && eachOnce(), "one Red Alert 3 number for each AIStateType" );

/// Red Alert 3's number for one of Generals' states
constexpr StateID ra3Of( Int aiStateType ) { return FROM.ra3[aiStateType]; }

const char *ra3Name( Int mode, StateID id );	// (below the table: the original's class of a number)

/// (F10) the aircraft's modes, the original's main machines (IDA round 22 B 22.3.0 / 22.3.3, E1): 1 CombinedHelicopter
/// 81DE50, 2 Helicopter 80EE50, 13 TransportHelicopter 810B20 (the helicopters: 2's rows, 1 and 13 add rows not ours),
/// 4 Jet, 15 DiveBomberJet and Uprising 16 GunshipJet 80F710, 14 StrafingRun 810A10 (the five root machines)
Bool aircraftMode( Int mode ) { return mode == 1 || mode == 2 || mode == 4 || mode == 13 || mode == 14 || mode == 15 || mode == 16; }

/// (F10) CSE_RA3_AIRCRAFT_OLD=1: the aircraft keep RA3JetAIUpdate's machine (HeliAIStateMachine), as before (no
/// SageMachine at SITE_JET)
Bool aircraftOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_OLD")[0] == '1';
	return old;
}

/// (06b) the aircraft's 16, 93, 94 and 95, as in the original's tables (AIR_STANCE_ROWS). CSE_RA3_AIR_STANCE_OLD=1: none of them, a
/// guarding aircraft on Generals' guard and guard-retaliate, as before
Bool airStanceRootsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AIR_STANCE_OLD");
	return sageAIStates112() && !( old != nullptr && old[0] == '1' );
}

/// (06b) an aircraft on the ground in its root's 0 or 1011: the original's is in 1011 UnitAIPArkedState there (54's child 812990, or
/// 80EE50's first state), whose update does nothing (8805C0) and whose only condition is 80DDD0 -> 1014. Ours may be in 0 (a new one, one
/// let down), which stands for it: no look for targets and no stance then, or 16's child 8377B0 -> 812610 would take off at once
Bool aircraftOnGround( State *state )
{
	if ( !airStanceRootsOn() || !aircraftMode( static_cast<const SageMachine *>( state->getMachine() )->getMode() ) )
		return false;
	// (80EE50, 80F710, E1) the helicopters' roots begin in 1011 here too (buildAircraftRoots) and 0 is 0: the stance's root at once, on the
	// ground as well; a jet that is made anywhere but on its airfield goes up by itself. CSE_RA3_AIR_BORN_STATE_OLD=1: as before
	if ( RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_AIR_BORN_STATE_OLD") ) )
		return false;
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( state->getMachineOwner()->getAI() );
	return jet != nullptr && !jet->ra3Flying() && !( RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_FLYING_1002_OLD") ) &&
		state->getMachineOwner()->isAirborneTarget() );
}

Bool rauAiFsmOld()
{
	const char *old = CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD");
	return old != nullptr && old[0] == '1';
}

/// (F10) is this mode's machine the native aircraft one. CSE_RA3_AIRCRAFT_MODES=<list> (say 2,4): only those modes (the
/// others as before), to check the replays one mode at a time (r22 B build plan 5: 2 -> 1 -> 13 -> 4 -> 15 -> 14); not
/// set: all six
Bool aircraftNative( Int mode )
{
	if ( aircraftOld() || !aircraftMode( mode ) )
		return false;
	const char *list = CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_MODES");
	if ( list == nullptr || list[0] == 0 )
		return true;
	for ( const char *p = list; *p; )
	{
		char *end = nullptr;
		const long m = strtol( p, &end, 10 );
		if ( end == p )
		{
			++p;
			continue;
		}
		if ( m == mode )
			return true;
		p = end;
	}
	return false;
}

/// (F10) RA3JetAIUpdate's own states (Generals' JetAIStateType 1001 .. 1014: RA3JetAIUpdate::RA3JetState) in the aircraft's
/// machine: 3000 + (n - 1000), apart from Red Alert 3's numbers (its 1001 / 1002 / 1007 / 1010 / 1011 / 1013 / 1014 are
/// other states there); RETURNING_FOR_LANDING is the native 54 (not in mode 14, whose 54 is another state:
/// ReturnToSourceAndEnter, 804220, not ours), and the helicopters' native landing rows answer as the jet states they
/// stand for (RA3JetAIUpdate asks for RELOAD_AMMO ...)
const StateID JET_ONLY_BASE = 3000;
const StateID AIR_RETURN_FOR_LANDING = 54;
Bool jetStateType( StateID id )
{
	return id >= (StateID)RA3JetAIUpdate::RA3_JET_TAXI_FROM_HANGAR && id <= (StateID)RA3JetAIUpdate::RA3_JET_LAND_HERE;
}

StateID fromGenerals( Int mode, StateID aiStateType )
{
	// (F10) the aircraft's machine: RA3JetAIUpdate's states (and mode 7 when a RA3JetAIUpdate asks for UnitAIStateMachine)
	if ( jetStateType( aiStateType ) && ( aircraftNative( mode ) || ( !rauAiFsmOld() && !aircraftOld() ) ) )
		return aiStateType == (StateID)RA3JetAIUpdate::RA3_JET_RETURNING_FOR_LANDING && aircraftNative( mode ) && mode != 14 ? AIR_RETURN_FOR_LANDING
			: JET_ONLY_BASE + aiStateType - 1000;
	if ( aiStateType < GENERALS_STATES )
		return FROM.ra3[aiStateType];
	// (11-02 audit) an RA3-only state as an AIStateType (RA3_ONLY_BASE + n): back to n (joinTeam reads and sets again)
	if ( aiStateType >= RA3_ONLY_BASE && aiStateType < RA3_ONLY_BASE + GENERALS_ONLY_BASE )
		return aiStateType - RA3_ONLY_BASE;
	// the machine's own ids (EXIT_MACHINE_WITH_SUCCESS / FAILURE, MACHINE_DONE_STATE_ID, INVALID_STATE_ID) and anything
	// else as they are
	return aiStateType;
}

StateID toGenerals( Int mode, StateID ra3State )
{
	if ( !rauAiFsmOld() && !aircraftOld() && ra3State > JET_ONLY_BASE && jetStateType( ra3State - JET_ONLY_BASE + 1000 ) )
		return ra3State - JET_ONLY_BASE + 1000;
	// (F10) the aircraft's machine: RA3JetAIUpdate's states, and the native ones that stand for them
	if ( aircraftNative( mode ) )
	{
		if ( ra3State > JET_ONLY_BASE && jetStateType( ra3State - JET_ONLY_BASE + 1000 ) )
			return ra3State - JET_ONLY_BASE + 1000;
		switch ( ra3State )
		{
			case AIR_RETURN_FOR_LANDING:
				if ( mode != 14 )
					return RA3JetAIUpdate::RA3_JET_RETURNING_FOR_LANDING;
				break;
			case 1013: return RA3JetAIUpdate::RA3_JET_ORIENT_FOR_PARKING_PLACE;
			case 1010: return RA3JetAIUpdate::RA3_JET_LANDING;
			case 1014: return RA3JetAIUpdate::RA3_JET_RELOAD_AMMO;
			case 1011: return AI_IDLE;	// (parked: Generals' idle after RELOAD_AMMO)
			default: break;
		}
	}
	// (S-C1) 54 MoveToGoalAndEnter answers as Generals' AI_ENTER (OpenContain::onCollide's getEnterTarget, the "already
	// entering" checks) in the modes whose 54 it is (the aircraft's 54 is their landing, above)
	if ( ra3State == RA3States::MOVE_TO_GOAL_AND_ENTER && !aircraftMode( mode ) )
		return AI_ENTER;
	if ( ra3State >= GENERALS_ONLY_BASE && ra3State < GENERALS_ONLY_BASE + GENERALS_STATES )
		return ra3State - GENERALS_ONLY_BASE;
	if ( ra3State >= (StateID)EXIT_MACHINE_WITH_SUCCESS )
		return ra3State;
	for ( StateID g = 0; g < GENERALS_STATES; ++g )
		if ( FROM.ra3[g] == ra3State )
			return g;
	// a Red Alert 3 state Generals does not have: no Generals value (no comparison of the shared code holds)
	if ( RA3Game::gapLogging() )
	{
		static bool written[RA3_ONLY_BASE];
		if ( ra3State < RA3_ONLY_BASE && !written[ra3State] )
		{
			written[ra3State] = true;
			char what[128];
			snprintf( what, sizeof(what), "AI state %u (%s) asked for as a Generals AIStateType", (unsigned)ra3State,
				ra3Name( mode, ra3State ) );
			RA3Game::gapNote( "rule", what, "SageMachine" );
		}
	}
	return RA3_ONLY_BASE + ra3State;
}

//-------------------------------------------------------------------------------------------------
// the native states (F1)
//-------------------------------------------------------------------------------------------------

Int ra3Status( const char *name );								// (below)
StateMachine *rootMachineOf( StateMachine *machine );

/// a state that is 1.12's own now: Red Alert 3's and Uprising's games, unless its switch (each at its state) is 1. Command & Conquer 3's
/// games: what RA3FsmTableOld.inl has
static Bool stateOf112( const char *old )
{
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
static Bool rootRowsOf112() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_ROOT_ROWS_OLD") ); }
static void dropForeignRows( SageFsm::StateDef *rows, UnsignedShort &count );	// (below)

/// 6FB400: its place claimed in the pathfinder's cells
static void claimPlace( Object *obj )
{
	if ( RA3Pathfinder::ra3MoveEndClaimOn() )
		RA3Pathfinder::get()->ra3ClaimOwnPlace( obj );
}

/// 717480 with no target: the AI's record empty (835720: neither an object nor a point), then every weapon slot's (6F8A20); what is inside loses its AI's
/// target too (6DD080 for each, but not in a HORDE). Not here: a SLAVE_OWNER's slaves (6DDDA0): no object of the data is one
static void takeTargetAway( Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr )
		return;
	ai->setCurrentVictim( nullptr );
	if ( RA3AIUpdateInterface *own = RA3AIUpdateInterface::fromAI( ai ) )
		own->ra3ForgetShots();
	const ContainModuleInterface *contain = obj->getContain();
	const ContainedItemsList *inside = contain != nullptr ? contain->getContainedItemsList() : nullptr;
	if ( inside != nullptr && !RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ) )
		for ( Object *passenger : *inside )
			if ( AIUpdateInterface *theirs = passenger->getAI() )
				theirs->setCurrentVictim( nullptr );
	for ( Int i = 0; i < MAX_TURRETS; ++i )
	{
		ai->setTurretTargetObject( (WhichTurretType)i, nullptr, FALSE );
		ai->setTurretTargetPosition( (WhichTurretType)i, nullptr );
	}
	if ( RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI( ai ) )
	{
		ra3->ra3SetSlotTurretTargets( nullptr, FALSE );
		ra3->ra3SetSlotTurretTargetPositions( nullptr );
	}
}

/// a state that keeps nothing. Version 1 (a save from before) had Zero Hour's state inside: read past it
static void xferNoData( Xfer *xfer, StateMachine *machine, void (*readOld)( Xfer *, StateMachine * ) )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if ( version < 2 )
		readOld( xfer, machine );
}

#include "RA3FsmTableOld.inl"

static void readOldIdle( Xfer *xfer, StateMachine *machine )
{
	SageAIIdleState *old = newInstance(SageAIIdleState)( machine, SageAIIdleState::DO_NOT_LOOK_FOR_TARGETS );
	xfer->xferSnapshot( old );
	deleteInstance( old );
}
static void readOldDead( Xfer *xfer, StateMachine *machine )
{
	SageAIDeadState *old = newInstance(SageAIDeadState)( machine );
	xfer->xferSnapshot( old );
	deleteInstance( old );
}

/// 0 UnitAIIdleState (vtable C51818, E1: enter 7EEE50 -> 6FB400, update 8805C0, exit 5B8550) nothing but its place claimed; its conditions
/// take one with a stance to that stance's root at once, and those look for targets
class RA3UnitIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitIdleState, "RA3UnitIdleState" )
public:
	RA3UnitIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { claimPlace( getMachineOwner() ); return STATE_CONTINUE; }
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override { xferNoData( xfer, getMachine(), &readOldIdle ); }
	virtual void loadPostProcess() override { }
};
RA3UnitIdleState::~RA3UnitIdleState() { }

/// 42 UnitAIBusyState (enter 8805C0, update 8805C0, exit 5FF8A0, xfer 7EDCC0): nothing at all, until something else changes
/// the state; busy (State::isBusy: its row's SF_BUSY). As Generals' AIBusyState: no gap
class RA3UnitBusyState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitBusyState, "RA3UnitBusyState" )
public:
	RA3UnitBusyState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return STATE_CONTINUE; }
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3UnitBusyState::~RA3UnitBusyState() { }

/// the looks a dying unit loses (801FF0, 8082B0): five of each of the seven kinds 719AB0 gives for the slots 0 to 4 (none for the sixth),
/// then MOVING (143) and ENGAGED (67)
static const ModelConditionFlags &looksOfTheLiving()
{
	static const ModelConditionFlagType GONE[] =
	{
		MODELCONDITION_FIRING_A, MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_RELOADING_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_A,
		MODELCONDITION_RELOADING_A, MODELCONDITION_PREATTACK_A, MODELCONDITION_USING_WEAPON_A,
		MODELCONDITION_FIRING_B, MODELCONDITION_FIRING_OR_PREATTACK_B, MODELCONDITION_FIRING_OR_RELOADING_B, MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
		MODELCONDITION_RELOADING_B, MODELCONDITION_PREATTACK_B, MODELCONDITION_USING_WEAPON_B,
		MODELCONDITION_FIRING_C, MODELCONDITION_FIRING_OR_PREATTACK_C, MODELCONDITION_FIRING_OR_RELOADING_C, MODELCONDITION_BETWEEN_FIRING_SHOTS_C,
		MODELCONDITION_RELOADING_C, MODELCONDITION_PREATTACK_C, MODELCONDITION_USING_WEAPON_C,
		MODELCONDITION_FIRING_D, MODELCONDITION_FIRING_OR_PREATTACK_D, MODELCONDITION_FIRING_OR_RELOADING_D, MODELCONDITION_BETWEEN_FIRING_SHOTS_D,
		MODELCONDITION_RELOADING_D, MODELCONDITION_PREATTACK_D, MODELCONDITION_USING_WEAPON_D,
		MODELCONDITION_FIRING_E, MODELCONDITION_FIRING_OR_PREATTACK_E, MODELCONDITION_FIRING_OR_RELOADING_E, MODELCONDITION_BETWEEN_FIRING_SHOTS_E,
		MODELCONDITION_RELOADING_E, MODELCONDITION_PREATTACK_E, MODELCONDITION_USING_WEAPON_E,
		MODELCONDITION_MOVING, MODELCONDITION_ENGAGED
	};
	static ModelConditionFlags s_flags;
	static Bool s_made = FALSE;
	if ( !s_made )
	{
		for ( const ModelConditionFlagType gone : GONE )
			s_flags.set( gone );
		s_made = TRUE;
	}
	return s_flags;
}

/// 13 UnitAIDeadState (vtable C51020, E1). The enter (801FF0): the AI's and every weapon slot's target gone (717480), the looks above off and
/// DYING (144) on, the frame's object change told to the scripts (5571C0), an infantry's goal and place out of the pathfinder's cells
/// (6A9CD0 -> 6A8EB0, not to add: 69D5F0, 69D610). The update (7EE860): the locomotor's goal none (AI vt+624), dead (727890); it slows
/// nobody down. The exit (8020F0): DYING off. Every root's 13; mode 0's AIDeadState (C529A0) has all but 717480 in its enter (8082B0)
class RA3UnitDeadState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitDeadState, "RA3UnitDeadState" )
public:
	RA3UnitDeadState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		if ( static_cast<const SageMachine *>( getMachine() )->getMode() != 0 )
			takeTargetAway( obj );
		obj->clearAndSetModelConditionFlags( looksOfTheLiving(), MAKE_MODELCONDITION_MASK( MODELCONDITION_DYING ) );
		TheScriptEngine->notifyOfObjectCreationOrDestruction();
		if ( obj->isKindOf( KINDOF_INFANTRY ) )
		{
			TheAI->pathfinder()->removeGoal( obj );
			TheAI->pathfinder()->removePos( obj );
		}
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		if ( AIUpdateInterface *ai = obj->getAI() )
			ai->setLocomotorGoalNone();
		obj->setEffectivelyDead( true );
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override { getMachineOwner()->clearModelConditionState( MODELCONDITION_DYING ); }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override { xferNoData( xfer, getMachine(), &readOldDead ); }
	virtual void loadPostProcess() override { }
};
RA3UnitDeadState::~RA3UnitDeadState() { }

static Bool gunshipStancesOn();	// (below)

/// mode 0's 0 AIIdleState (vtable C52940, E1: enter 7F0400, update 830470). It looks again after the AI data's IdleTargetTime (+48), 0 seconds in every
/// object of 1.12's, so each frame, and without the random first wait of up to as much
class RA3PlainIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PlainIdleState, "RA3PlainIdleState" )
public:
	RA3PlainIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_count( STANCE_COUNT ), m_fresh( FALSE ) { }
	virtual StateReturnType onEnter() override
	{
		m_count = STANCE_COUNT;
		m_fresh = TRUE;
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		if ( obj->testStatus( OBJECT_STATUS_IS_FIRING_WEAPON ) )	// (79A940, 6FEBA0: a weapon of its set in its state 2, WeaponFireState)
			return STATE_CONTINUE;
		settle( obj, ai );
		// every fifteenth update, a unit with a stance and not INSIDE_GARRISON goes on to 76, AIGoingIdleState, by its failure (no object of mode 0 has a stance)
		if ( !RA3WeaponStatuses::isOn( obj, "INSIDE_GARRISON" ) && --m_count == 0 )
		{
			m_count = STANCE_COUNT;
			if ( RA3StancesBehavior::of( obj ) != nullptr && static_cast<const SageMachine *>( getMachine() )->rowFor( 76 ) != nullptr )
				return STATE_FAILURE;
		}
		if ( getMachine()->isLocked() )
			return STATE_CONTINUE;
		if ( obj->isKindOf( KINDOF_CAN_BE_REPULSED ) && ai->isIdle() && TheAI->findClosestRepulsor( obj, obj->getVisionRange() ) != nullptr )
		{
			getMachine()->setState( AI_MOVE_AWAY_FROM_REPULSORS );
			return STATE_CONTINUE;
		}
		(void)ai->checkForCrateToPickup();	// (73ACA0: never one)
		if ( obj->isDisabledByType( DISABLED_PARALYZED ) || obj->isDisabledByType( DISABLED_EMP ) ||	// (and its 8, TEMPORARILY_BUSY: ours has none)
			obj->isKindOf( KINDOF_HARVESTER ) )
			return STATE_CONTINUE;
		if ( Object *target = ai->getCurrentVictim() )
		{
			if ( RA3WeaponStatuses::isOn( obj, "FORCE_ATTACKING" ) )	// (6FB7D0)
				ai->aiForceAttackObject( target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
			else
				ai->aiAttackObject( target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
		}
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	/** Xfer Method
		* Version Info
		* 1: (RA3UnitIdleState's in this place) Zero Hour's idle inside
		* 2: its two fields
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 2;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		if ( version < 2 )
		{
			readOldIdle( xfer, getMachine() );
			return;
		}
		xfer->xferInt( &m_count );
		xfer->xferBool( &m_fresh );
	}
	virtual void loadPostProcess() override { }
private:
	enum { STANCE_COUNT = 15 };
	/// 7F8DC0, at the first update: an idle unit on the ground, and in a horde (status 40) the horde is idle, claims its place; then the
	/// locomotor's goal and the path go
	void settle( Object *obj, RA3AIUpdateInterface *ai )
	{
		if ( !m_fresh )
			return;
		m_fresh = FALSE;
		Bool carrierIdle = TRUE;
		if ( RA3WeaponStatuses::isOn( obj, "HORDE_MEMBER" ) )
		{
			const Object *carrier = obj->getContainedBy();
			carrierIdle = carrier != nullptr && carrier->getAI() != nullptr && carrier->getAI()->isIdle();
		}
		const Coord3D *at = obj->getPosition();
		if ( ai->isIdle() && ai->isDoingGroundMovement() && carrierIdle && ( at->x != 0.0f || at->y != 0.0f || at->z != 0.0f ) )
			TheAI->pathfinder()->updateGoal( obj, at, obj->getLayer() );
		ai->setLocomotorGoalNone();
		ai->destroyPath();
	}
	Int m_count;		///< (+34)
	Bool m_fresh;		///< (+37)
};
RA3PlainIdleState::~RA3PlainIdleState() { }

State *makePlainIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3PlainIdleState)( machine, def ); }

/// CSE_RA3_IDLE_STATE_OLD=1: Zero Hour's idle inside 0, its look for targets too, as before. Mode 0's 0 is another class (AIIdleState, C52940)
State *makeIdle( StateMachine *machine, const SageFsm::StateDef &def )
{
	const SageMachine *root = dynamic_cast<const SageMachine *>( machine );
	const Bool plain = root != nullptr && ( root->getMode() == 0 || ( root->getMode() == 16 && !gunshipStancesOn() ) );
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_IDLE_STATE_OLD") ) && !plain )
		return newInstance(RA3UnitIdleState)( machine, def );
	return newInstance(RA3UnitIdleOldState)( machine, def );
}
State *makeBusy( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitBusyState)( machine, def ); }
/// CSE_RA3_DEAD_STATE_OLD=1: Zero Hour's dead state inside 13 (three slots' looks, infantry slowed by a fifth each frame), as before
State *makeDead( StateMachine *machine, const SageFsm::StateDef &def )
{
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_DEAD_STATE_OLD") ) )
		return newInstance(RA3UnitDeadState)( machine, def );
	return newInstance(RA3UnitDeadOldState)( machine, def );
}

//-------------------------------------------------------------------------------------------------
// (rules 4, M3 item 3) giving way: 26 UnitAIMoveOutOfTheWayState and its child, 803120 MoveOutOfTheWayStateMachine (IDA
// round 17 b1 state_defs.tsv, E2; 17.1.3.3 / .5 / .6; test11 S2, E3)
//-------------------------------------------------------------------------------------------------

/// 26 UnitAIMoveOutOfTheWayState (mode 7 (810BD0) and 81DEE0: enter 803300, update 7F49B0, exit 7EF320, cleanup 803370).
/// Entered directly by command 48 (AIUpdateInterface::privateMoveAwayFromUnit: the askers in AI+488 / 492), it builds
/// 803120 and runs it; success or failure, idle (0), the old order gone. Its cleanup: the path dropped, the askers and
/// AI+1084 cleared (RA3AIUpdateInterface::ra3EndMoveOutOfTheWay)
static Bool giveWay86On();
class RA3UnitMoveOutOfTheWayState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitMoveOutOfTheWayState, "RA3UnitMoveOutOfTheWayState" )
public:
	RA3UnitMoveOutOfTheWayState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( giveWay86On() )
			getMachineOwner()->setModelConditionState( MODELCONDITION_MOVING_OUT_OF_THE_WAY );
		return enterChild();
	}
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override
	{
		if ( giveWay86On() )
			getMachineOwner()->clearModelConditionState( MODELCONDITION_MOVING_OUT_OF_THE_WAY );
		if ( !giveWay86On() )
			releaseChild();
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai )
			RA3AIUpdateInterface::fromAI(ai)->ra3EndMoveOutOfTheWay();
		releaseChild();
	}
protected:
	/// (803300) the root's goal object, which 755CD0 made the asker, and nothing else
	virtual void prepareChild( SageChildMachine *child ) override
	{
		if ( giveWay86On() )
			child->setGoalObject( getMachineGoalObject() );
		else
			SageState::prepareChild( child );
	}
};
RA3UnitMoveOutOfTheWayState::~RA3UnitMoveOutOfTheWayState() { }

/// 8 UnitAITimedIdleState (enter 7EF3B0: the count from its parameter; update 7EF3C0: one less each update, at 0
/// success; 17.1.3.5): 803120 gives it 1, so one empty update first. As the original: no gap
class RA3TimedIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TimedIdleState, "RA3TimedIdleState" )
public:
	RA3TimedIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_count( 0 ) { }
	/// (C51E08's +36: 7A8B70, E2) it is idle: an aircraft that waits for a place to land (8), a miner that waits for ore or a refinery (2002, 2003).
	/// CSE_RA3_WAIT_IDLE_OLD=1: by its row
	virtual Bool isIdle() const override { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_WAIT_IDLE_OLD") ) || SageState::isIdle(); }
	virtual StateReturnType onEnter() override { m_count = getDef().param; return STATE_CONTINUE; }
	virtual StateReturnType update() override { return --m_count <= 0 ? STATE_SUCCESS : STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferInt( &m_count );
	}
	virtual void loadPostProcess() override { }
private:
	Int m_count;
};
RA3TimedIdleState::~RA3TimedIdleState() { }

/// 85 UnitAIGetMoveAwayFromPathState (enter 7EECB0 -> 73B350 -> 6B4CF0 type 7, update 8805C0; 17.1.3.4): a spot off the
/// way of the last two askers' paths, and the goal; none: failure, to 8 when the search ran out of its budget, else 9999.
/// Ours: RA3AIUpdateInterface::ra3FindMoveAwayPath (RA3PathAway.cpp), the path set; none: 9999. (7EECB0, E1: +12 = 8 or 9999) the frame's searches used up: 8 idles a frame and
/// 85 looks again: here it stays in 85 that frame. CSE_RA3_AWAY_BUDGET_OLD=1: 9999 too, it does not give way, as before
class RA3GetMoveAwayFromPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GetMoveAwayFromPathState, "RA3GetMoveAwayFromPathState" )
public:
	RA3GetMoveAwayFromPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		RA3Pathfinder::get()->ra3TakeAwayOverBudget();
		// (7EECB0, E1) the one it makes way for is the machine's goal object: AI+488 and +492 are empty if it was asked again while it waited in 8 (755CD0
		// writes them and sets 26 again, and the 26 left, 803370, clears them). None: failure. CSE_RA3_WAIT_IDLE_OLD=1 (8 is not idle, nobody asks again): by AI+488
		const Bool byGoal = giveWay86On() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_WAIT_IDLE_OLD") );
		Object *asker = byGoal ? getMachineGoalObject() : nullptr;
		if ( ai && ( !byGoal || asker != nullptr ) && RA3AIUpdateInterface::fromAI(ai)->ra3FindMoveAwayPath( asker ) )
		{
			// (7EECB0) the path's end is the machine's point; 83 then takes the goal object's place, the asker's, as the original's does
			if ( giveWay86On() && ai->getPath() != nullptr && ai->getPath()->getLastNode() != nullptr )
				getMachine()->setGoalPosition( ai->getPath()->getLastNode()->getPosition() );
			return STATE_SUCCESS;
		}
		const Bool again = RA3Pathfinder::get()->ra3TakeAwayOverBudget() && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_AWAY_BUDGET_OLD") );
		return again ? STATE_CONTINUE : STATE_FAILURE;
	}
	virtual StateReturnType update() override { return onEnter(); }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3GetMoveAwayFromPathState::~RA3GetMoveAwayFromPathState() { }

/// the child machine a state is in (its own fields: SageChildMachine::getCursor ...)
SageChildMachine *childOf( State *state ) { return static_cast<SageChildMachine *>( state->getMachine() ); }

/// (rules 4, the dock package W2) CSE_RA3_DOCK_SNAP_OLD=1: the dock's moves without the +124 (every bone adjusted), as before
/// (rules 4, the dock package) CSE_RA3_SKIPMOVE_SNAP_OLD=1: 104 tests the machine's point, as before
Bool skipMoveSnapOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_SKIPMOVE_SNAP_OLD") && CSE_LOGIC_ENV("CSE_RA3_SKIPMOVE_SNAP_OLD")[0] == '1';
	return old;
}

Bool dockSnapOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_DOCK_SNAP_OLD") && CSE_LOGIC_ENV("CSE_RA3_DOCK_SNAP_OLD")[0] == '1';
	return old;
}

/// (the dock package W2) the machine's +124 (6FBFD0's): set (adjust) or cleared (CHILD_NO_ADJUST)
static void setAdjust( SageChildMachine *machine, Bool adjust )
{
	const UnsignedInt flags = machine->getFlags() & ~(UnsignedInt)SageChildMachine::CHILD_NO_ADJUST;
	machine->setFlags( adjust ? flags : flags | SageChildMachine::CHILD_NO_ADJUST );
}

/// (the dock package W2) a state's machine has the +124 cleared (only a dock move's child, or the dock machine itself)
static Bool noAdjust( State *state )
{
	const SageChildMachine *machine = dynamic_cast<const SageChildMachine *>( state->getMachine() );
	return machine && ( machine->getFlags() & SageChildMachine::CHILD_NO_ADJUST ) != 0;
}

/// CustomSageEngine (rules 4, SG2 11-22, E30; IDA r27 w27.c 7F62C0, r37 guard37.c 622-735 (7FF410, 609A70), gs27.c 6114D0 / 6FBFD0,
/// E1; E2 60D864 / 7F6311; claude_docs/r37_result_A.md 2.1) the move machines' +124 "may adjust" byte: 1 as a machine is
/// made (60D7C0), 0 in the child of 16 UnitAIGuardPositionState (and of the classes with its enter 7F62C0: the Disguise one),
/// copied into the move child by 1's enter (609A70, unconditionally). 6114D0 (104's and 83's enter: ours 104 and 85) neither
/// picks nor calls 6ACF10 when it is 0: the goal is claimed where it is (the guard's way home is not snapped; test9 40).
/// Beside SageChildMachine's flags (CHILD_NO_ADJUST is the dock package's +124, with its own rule: no claim, 86 keeps the
/// locomotor's goal). Not mapped: 7F6B40's writer (the owner's KindOf 272 CRUSH_CRUSHABLE_BUILDINGS, r34 mtg34.c: not
/// imported, no Red Alert 3 object has it in the SDK's XML), 7F6940's read (86's arrival keeps the locomotor's goal when 0).
/// CSE_RA3_MAYADJUST_OLD=1: none of it, as before
static const UnsignedInt CHILD_NO_PICK = 16;
static Bool mayAdjustOn() { return RA3Pathfinder::ra3Rules4Game() && !RA3Pathfinder::ra3MayAdjustOld(); }
/// (SG2) a state's machine has the +124 0 (the guard's)
static Bool noPick( State *state )
{
	const SageChildMachine *machine = dynamic_cast<const SageChildMachine *>( state->getMachine() );
	return mayAdjustOn() && machine && ( machine->getFlags() & CHILD_NO_PICK ) != 0;
}
/// (SG2, MAYADJUST; R38A R38-01, E1: 6FBFD0 = not PARACHUTING (status 8), not IS_LEAVING_FACTORY (status 93), then the
/// +124) nor for a unit dropping or leaving its factory: the exit path's end (the rally point) as it is (exitloco 60 / 70).
/// With CSE_RA3_LEAVING93_OLD=1 ours never sets 93: a machine of 7's exit (CHILD_EXIT_PRODUCTION; 7 sets 93 first, 802610)
/// (G-17: 7 sets 93 now, as 802610, unless CSE_RA3_LEAVING93_OLD=1: the same window; the machine's flag kept)
/// CustomSageEngine (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1; R52TA-3, r52_result_TA 2: 6FBFD0 refuses the pick by status 93
/// alone, and 93 goes with the first leg (84), E2; t52a: the rally point 5123.3 picked to 5130, 5310.3 to 5321, E3) under
/// RA3AIUpdateInterface::ra3ExitLeg1On the exit machine's flag bars no pick by itself: the first leg by the status above, the second leg
/// picked as any move's end. With CSE_RA3_EXIT_ONE_POINT_OLD=1 a unit without a rally point has the door point twice (Generals' doubled
/// destination; the original's list has it once, 7B6A00, R39B-1, E1): that repeated point is not picked, as before, or a unit would be moved off its door
/// point by a leg the original does not have. CSE_RA3_EXIT_LEG1_OLD=1: every leg of the exit machine barred, as before
static Bool ra3ExitPointRepeats( const Object *obj, const SageChildMachine *machine )
{
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	const Int i = machine->getCursor();
	if ( ai == nullptr || i < 1 )
		return FALSE;
	const Coord3D *p = ai->friend_getGoalPathPosition( i );
	const Coord3D *q = ai->friend_getGoalPathPosition( i - 1 );
	return p != nullptr && q != nullptr && p->x == q->x && p->y == q->y;
}
static Bool pickBarred( State *state )
{
	if ( noPick( state ) )
		return TRUE;
	if ( !mayAdjustOn() )
		return FALSE;
	const Object *obj = state->getMachineOwner();
	static const Int leaving = RA3WeaponStatuses::statusIndex( "IS_LEAVING_FACTORY" );
	if ( obj != nullptr && ( obj->testStatus( OBJECT_STATUS_PARACHUTING ) || ( leaving >= 0 && RA3WeaponStatuses::isOn( obj, leaving ) ) ) )
		return TRUE;
	const SageChildMachine *machine = dynamic_cast<const SageChildMachine *>( state->getMachine() );
	if ( RA3AIUpdateInterface::ra3ExitLeg1On() )	// (E265 12-16, EXIT_LEG1: ra3ExitPointRepeats)
		return machine && ( machine->getFlags() & SageChildMachine::CHILD_EXIT_PRODUCTION ) != 0 && ra3ExitPointRepeats( obj, machine );
	return machine && ( machine->getFlags() & SageChildMachine::CHILD_EXIT_PRODUCTION ) != 0;
}

/// Red Alert 3's object status, by its name (-1: not known)
Int ra3Status( const char *name ) { return RA3WeaponStatuses::statusIndex( name ); }

/// (rules 4, F2 part 3) CSE_RA3_ROTATE_ANGLE_OLD=1: 87 succeeds at once and the AI turns to the order's facing once idle
/// (AIUpdateInterface, S3-3), as before
Bool rotateAngleOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ROTATE_ANGLE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ROTATE_ANGLE_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3) CSE_RA3_ATTACK_OLD=1: the root states 10 / 11 / 9 neutral (Generals' AIAttackState), as before
Bool attackOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3 old way 1) CSE_RA3_ATTACK_APPROACH_OFF=1: 1 UnitAIMoveToAttackObjectState's child is 803CB0 (the plain
/// move to where the target was) instead of 8036B0 with our attack path and no wall
Bool attackApproachOff()
{
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_ATTACK_APPROACH_OFF") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_APPROACH_OFF")[0] == '1';
	return off;
}

/// (rules 4, F3 old way 2) CSE_RA3_ATTACK_AIMPOS_OFF=1: 92 UnitAIAimFireAtPositionState only waits (no turn, no fire)
Bool attackAimPositionOff()
{
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_ATTACK_AIMPOS_OFF") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_AIMPOS_OFF")[0] == '1';
	return off;
}

/// (rules 4, F3 old way 3) CSE_RA3_ATTACK_FIRE_OFF=1: the attack machines never fire (nor give a turret its target)
Bool attackFireOff()
{
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_ATTACK_FIRE_OFF") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_FIRE_OFF")[0] == '1';
	return off;
}

/// (rules 4, F3-2; IDA round 22 A 22.1.8, E1) CSE_RA3_ATTACK_MINRANGE_OLD=1: 6FEA10 reads the weapon template's
/// AttackRange less 5 and the centres' distance (3D) (F3-1, round 21 A's reading of +8) instead of its
/// MinimumAttackRange less 5 and the edges' distance (2D)
Bool attackMinRangeOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_MINRANGE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_MINRANGE_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3-2; IDA round 22 A 22.1.8, E1) CSE_RA3_ATTACK_FINISHONCE_OLD=1: the weapon template's +314 clear
/// for every weapon (F3-1) instead of the weapon's FinishAttackOnceStarted: 6FED50 never busy, 81C350's veto for all
Bool attackFinishOnceOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_FINISHONCE_OLD")
		&& CSE_LOGIC_ENV("CSE_RA3_ATTACK_FINISHONCE_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3; IDA round 21 A items 5 / 10) CSE_RA3_ATTACK_FIREMOVE_OFF=1: status 115 (MATCH_TARGETS_SPEED) read by
/// nobody: 81C350 without its veto, the locomotor's top speed not capped to the target's (75C8C0, Locomotor.cpp)
Bool attackFireMoveOff()
{
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_ATTACK_FIREMOVE_OFF") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_FIREMOVE_OFF")[0] == '1';
	return off;
}

/// (rules 4, F3-3; IDA round 22 A change 6, E1) CSE_RA3_ATTACK_STEALTHCOND_OLD=1: 7F22E0 / 7F2320 are Generals' test
/// for an attack going on (getAbleToAttackSpecificObject: not possible), as F3-1, instead of 7185B0's "hidden from us"
Bool attackStealthCondOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_STEALTHCOND_OLD")
		&& CSE_LOGIC_ENV("CSE_RA3_ATTACK_STEALTHCOND_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3-3; IDA round 22 A change 7, E1) CSE_RA3_ATTACK_MOVED_OLD=1: 7FDD10's second half is status 157
/// tested and taken off (F3-1) instead of 7FDC60, which sets 157 when the target has moved away from the recorded point
Bool attackMovedOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_MOVED_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_MOVED_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3-3; IDA round 22 A change 8, E1) CSE_RA3_ATTACK_AIMWEAPON_OLD=1: 92's weapon (601580) is the current one
/// (F3-1's old way 2) instead of the first of the weapon set's with a target
Bool attackAimWeaponOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_AIMWEAPON_OLD")
		&& CSE_LOGIC_ENV("CSE_RA3_ATTACK_AIMWEAPON_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3-3; IDA round 22 A change 9, E1) CSE_RA3_ATTACK_REGION_OLD=1: 7F22B0 is "not able to attack" (F3-1)
/// instead of the region test (never in ours)
Bool attackRegionOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_REGION_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_REGION_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3-3; IDA round 22 A change 10, E1) CSE_RA3_ATTACK_REPLACE_OLD=1: 8202C0's replacement is the AI's
/// current victim (F3-1) instead of 4DEBA0's map (empty in ours: no replacement)
Bool attackReplaceOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_REPLACE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_REPLACE_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3-3; IDA round 22 A change 11, E1) CSE_RA3_ATTACK_WALL_OLD=1: 2000 finds no wall and 10 fails at once
/// (F3-1's old way 1) instead of 6A01A0 / 7F6760 and the attack on the blocker
Bool attackWallOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_WALL_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_WALL_OLD")[0] == '1';
	return old;
}

/// (rules 4, f3d; IDA round 23 B 23.3.5, E1) CSE_RA3_PREATTACK_OLD=1: 7F6760's time per shot is DelayBetweenShots' mean
/// and the FiringDuration (F3-3's reading of the +236 / +240 pairs) instead of PreAttackDelay's and FiringDuration's means
Bool preAttackOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_PREATTACK_OLD") && CSE_LOGIC_ENV("CSE_RA3_PREATTACK_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3-3; IDA round 22 A changes 13 / 22.2, E1) CSE_RA3_ATTACK_VICTIM_OLD=1: the roots give the AI's target
/// (AI+1156) their goal each frame and fire at the goal (F3-1) instead of the command's write and 837E90's (only with
/// no target), firing at the AI's target
Bool attackVictimOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_VICTIM_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_VICTIM_OLD")[0] == '1';
	return old;
}

/// (rules 4, F3-3b; IDA round 22 A change 12, E1) CSE_RA3_ATTACK_SPOT_OLD=1: 85 asks Generals' attack path
/// (requestAttackPath, F3-1's old way 1) instead of looking for 82B930's attack spot first
Bool attackSpotOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_SPOT_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_SPOT_OLD")[0] == '1';
	return old;
}

/// (P-B PF-08, SPOT20; IDA round 33 R33-11, r33_results_C.md section 2.5, E3: M7 t33r, the three back-offs 637 / 635 / 633 recomputed
/// cell by cell) 82B560 and 82B7D0 walk the original's cells of 20 (Red Alert 3's 20-unit cells, m_ra3Cells: their gate and
/// the footprint's types, RA3Pathfinder::ra3Spot20Fits), a cell's place 20X + 1 for an even footprint, the centre for an odd one
/// (68D0F0: ra3Spot20Point), in a rules-4 game with the cells; CSE_RA3_SPOT20_OLD=1: our cells of 10 (F3-3b's), as before
Bool spot20On()
{
	if ( !RA3Pathfinder::ra3Rules4Game() || TheAI == nullptr || TheAI->pathfinder() == nullptr || !RA3Pathfinder::get()->ra3Spot20Cells() )
		return false;
	return !( CSE_LOGIC_ENV("CSE_RA3_SPOT20_OLD") && CSE_LOGIC_ENV("CSE_RA3_SPOT20_OLD")[0] == '1' );
}

/// (rules 4, f3d; IDA round 23 B 23.3.4, E1) CSE_RA3_ATTACK_ANTIMASK_OLD=1: 81C350 (attackInRange) and 85's attack spot
/// (spotInReach) ask only the current weapon's range (F3-3 / F3-3b), not 7421B0's anti-mask test first
Bool attackAntiMaskOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_ANTIMASK_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_ANTIMASK_OLD")[0] == '1';
	return old;
}

/// 7138F0 (IDA round 23 B 23.3.4, fa23.c E1): the start of a weapon slot's "can attack it" 7421B0 (the slot base's
/// vt+0x34, round 21 vtables.tsv E2), which Slot_match52 asks of every slot for 81C350 (and 804620 for 85's spot):
/// the target's classes (711780) meet the template's RequiredAntiMask (+208) and none of its ForbiddenAntiMask (+212);
/// then 725950's range. 759DF0's 747260 has the same test each frame (ours: Generals' weapon code refuses such a shot).
/// Ours: the weapon's masks (R11.2 (3) / (4): RequiredAntiMask = getAntiMask, ForbiddenAntiMask = getForbiddenAntiMask,
/// 711780 = the weapon set's getVictimAntiMask) through WeaponSet::antiMaskTakes, as the weapon set's choice (79B8D0)
/// has them. Mask_gate7 (+301) not ours. CSE_RA3_ATTACK_ANTIMASK_OLD=1: always
Bool weaponPointAntiTakes( const Weapon *weapon, const Coord3D *at )
{
	if ( weapon == nullptr || at == nullptr || attackAntiMaskOld() )
		return true;
	const char *waterAntiOld = CSE_LOGIC_ENV("CSE_RA3_WATER_ANTIMASK_SWEEP_OLD");
	if ( !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() ||
	     (waterAntiOld != nullptr && waterAntiOld[0] == '1') )
		return true;
	if ( (weapon->getAntiMask() & WEAPON_ANTI_RA3_SURFACE) == 0 )
	{
		// CustomSageEngine (Empire Playtest-2 E9, IDA 0x00759DF0): position targets strictly require ANTI_GROUND (bit 0 = WEAPON_ANTI_LAND)
		// or ANTI_WATER (bit 1 = WEAPON_ANTI_WATER); pure-AA weapons (e.g. Striker-VX ground mode, Sea-Wing water mode) must return false.
		const char *strictOld = CSE_LOGIC_ENV("CSE_RA3_POINT_ANTIMASK_STRICT_OLD");
		if ( !(strictOld != nullptr && strictOld[0] == '1') )
			return (weapon->getAntiMask() & (WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND | WEAPON_ANTI_WATER)) != 0;
		return true;
	}
	const Bool onWater = TheTerrainLogic && TheTerrainLogic->isUnderwater( at->x, at->y );
	const Int ptMask = onWater ? WEAPON_ANTI_WATER : (WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND);
	return (weapon->getAntiMask() & ptMask) != 0 && (RA3Weapon::orNone(weapon).getForbiddenAntiMask() & ptMask) == 0;
}

Bool anySlotTakesPoint( const Object *obj, const Coord3D *at )
{
	if ( obj == nullptr || at == nullptr )
		return true;
	Bool hasAnyWeapon = FALSE;
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const Weapon *w = obj->getWeaponInWeaponSlot( (WeaponSlotType)i );
		if ( w == nullptr )
			continue;
		hasAnyWeapon = TRUE;
		if ( weaponPointAntiTakes( w, at ) )
			return true;
	}
	return !hasAnyWeapon;
}

Bool weaponAntiTakes( const Weapon *weapon, const Object *target )
{
	if ( weapon == nullptr || target == nullptr || attackAntiMaskOld() )
		return true;
	return RA3WeaponSet::antiMaskTakes( weapon->getAntiMask(), target, RA3Weapon::orNone(weapon).getForbiddenAntiMask() );
}

/// Slot_match52's other slots (IDA round 23 B 23.3.4, E1: every slot is asked, 7421B0 each) when the current weapon's
/// masks refuse the target: a weapon in another of the owner's weapon slots whose masks take it and that reaches it
/// from `from` (Weapon::isWithinAttackRange from the owner's place, else isGoalPosWithinAttackRange). Each slot
/// by the weapon it has in use (7421B0): anySlotReaches. CSE_RA3_OTHER_SLOT_IN_USE_OLD=1: every other weapon asked, the
/// alternatives in one slot, too
static Bool anySlotReaches( const Object *obj, const Weapon *except, const Coord3D &from, const Object *target, const Coord3D *place, Bool nearToo, const Coord3D *asIfAt = nullptr );
Bool otherSlotReaches( const Object *obj, const Weapon *current, const Object *target, const Coord3D *from )
{
	if ( RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_OTHER_SLOT_IN_USE_OLD") ) )
		return anySlotReaches( obj, current, *from, target, nullptr, TRUE );
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const Weapon *weapon = obj->getWeaponInWeaponSlot( (WeaponSlotType)i );
		if ( weapon == nullptr || weapon == current || !weaponAntiTakes( weapon, target ) )
			continue;
		if ( from == obj->getPosition() ? weapon->isWithinAttackRange( obj, target )
			: weapon->isGoalPosWithinAttackRange( obj, from, target, target->getPosition() ) )
			return true;
	}
	return false;
}

/// (rules 4, F3-3b; IDA round 22 A change 4, E1) CSE_RA3_ATTACK_RANGE_OLD=1: a point's range is Weapon's
/// (isWithinAttackRange / isGoalPosWithinAttackRange, F3-2) instead of 725950's (the AttackRange less 10, the edge)
Bool attackRangeOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_RANGE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_RANGE_OLD")[0] == '1';
	return old;
}

/// (rules 4, f3d; IDA round 23 B 23.3.3, E1) CSE_RA3_RANGE_OBJ_OLD=1: an object's range is Weapon's (isWithinAttackRange /
/// isGoalPosWithinAttackRange, F3-3 / F3-3b) instead of 725950's object branch (objectInRange), and a point's reach
/// getAttackRange less 5 (F3-3b) instead of 713770's with its height term and UseCenterForRangeCheck
Bool rangeObjOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_RANGE_OBJ_OLD") && CSE_LOGIC_ENV("CSE_RA3_RANGE_OBJ_OLD")[0] == '1';
	return old;
}

/// (rules 4, F2 part 3) CSE_RA3_ROTATE_PATH_OLD=1: 37 succeeds at once (the old mover's turn at its start,
/// Locomotor::ra3StartTurn, as before)
Bool rotatePathOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ROTATE_PATH_OLD") && CSE_LOGIC_ENV("CSE_RA3_ROTATE_PATH_OLD")[0] == '1';
	return old;
}

/// 7EF080 (IDA round 19 fsm19.c 1392-1440, E1; 37's and 87's update 7EF130 jumps to it, 2902-2913): a step of the turn
/// to the machine's angle a (+84): d = a - the object's facing (+68), brought into (-pi, pi] (more than pi: less 2 pi,
/// at most -pi: plus 2 pi, as often as it takes); |d| pi/20 or more: the AI's locomotor goal that angle (its virtual
/// +620, setLocomotorGoalOrientation: the locomotor turns it at its own rate), go on (0); else the object's facing set
/// to a (7E3170, setOrientation), success (-1)
StateReturnType rotateStepTo( Object *obj, Real a )
{
	Real d = a - obj->getOrientation();
	while ( d > PI )
		d -= 2.0f * PI;
	while ( d <= -PI )
		d += 2.0f * PI;
	if ( fabs( d ) >= PI / 20.0f )
	{
		if ( AIUpdateInterface *ai = obj->getAI() )
			ai->setLocomotorGoalOrientation( a );
		return STATE_CONTINUE;
	}
	obj->setOrientation( a );
	return STATE_SUCCESS;
}
StateReturnType rotateStep( State *state ) { return rotateStepTo( state->getMachineOwner(), childOf( state )->getAngle() ); }

/// 820DB0 (83 UnitAIStartMoveState's enter; also the end of 820E60 / 820F20; round 18 fsm_child.c 3976-4020, E1): the
/// goal object's position into the machine's point; with a locomotor: the object's status 50 (NEXT_MOVE_IS_REVERSE)
/// set -> cleared and the locomotor's +164 set (it drives backwards), else +164 cleared; success. Ours: +164 is the
/// AI's reverse move (AIUpdateInterface::setRA3ReverseMove). Our reverse order sets it itself, just after the move
/// has started (RA3Commands::startReverseMoves, after this first 83): the same as the original's first 83 taking
/// status 50; a later 83 (the path made again, the next point) clears it, as the original's. One with a parent lets go of it
/// (820CB0: RA3AttachUpdate::ra3StartMove). Gap: 6114D0's other cases (see 104)
static Object *ra3ParkedAirfieldOf( const Object *goal );
static Object *ra3DisabledHarvesterDockOf( const Object *goal );
/// (7F5850, 8022B0, 7F6E70, E1) a parked aircraft and a broken miner at its dock: they decide what 15 ignores and nothing else. It is 15's machine that
/// may not pick; 54 ignores the thing itself, and its walk picks as any other. CSE_RA3_ENTER_PARKED_OLD=1: told by the thing entered, as before
static Bool parkedByFlag() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_ENTER_PARKED_OLD") ) && stateOf112( CSE_LOGIC_ENV("CSE_RA3_NESTED_MOVE_OBJECT_OLD") ); }
/// PICK_ALWAYS (E1 + E2): 6114D0 is called by 83 (820DB0) and 104 (7F4C20) and by nothing else (E2: its two callers). 83 picks for whatever flies too, 85
/// (801F90) only claims the place and asks for the way there, and 104 picks anew. CSE_RA3_PICK_ALWAYS_OLD=1: 83 on the ground alone, 85 once more and for what
/// hovers, 104 by what was picked last
static Bool pickAlways() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_PICK_ALWAYS_OLD") ) && stateOf112( CSE_LOGIC_ENV("CSE_RA3_PICK_AT_START_OLD") ); }
/// (6DD200, E1) its locomotor has a CirclingRadius (+88): it cannot stand anywhere, so no place is picked for it
static Bool circles( const Object *obj )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	return loco != nullptr && loco->getLocomotorTemplate()->getRA3CirclingRadius() > 0.0f;
}
/// (6114D0: AI vt+648 == 1, 690AD0, E1) a script sends it to where there are no cells: off the map
static Bool isSentOffMap( const AIUpdateInterface *ai, const Coord3D &place )
{
	return ai->getLastCommandSource() == CMD_FROM_SCRIPT &&
		( place.x < 0.0f || place.y < 0.0f || RA3Pathfinder::get()->ra3Cell( (Int)( place.x * 0.05f ), (Int)( place.y * 0.05f ) ) == nullptr );
}
/// (6114D0, 6FBFD0, 690AD0, E1) the place it can stand at next to where it is told to go (*place): 693A00's, and when that finds none 6ACF10's. Not for one that
/// circles, if its machine may not pick, if the thing it goes to is the one it ignores, or for a script that sends it off the map: FALSE, *place as it is
static Bool pickPlace( State *state, const Object *goalObj, Coord3D *place )
{
	Object *obj = state->getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if ( dynamic_cast<SageChildMachine *>( state->getMachine() ) == nullptr || ai == nullptr || ( pickAlways() ? circles( obj ) : !ai->isDoingGroundMovement() ) ||
		!ai->isAllowedToAdjustDestination() || !RA3Push::goalAdjust23( obj ) || pickBarred( state ) || noAdjust( state ) || obj->testStatus( OBJECT_STATUS_RIDER8 ) )
		return FALSE;
	if ( goalObj != nullptr && ( goalObj->getID() == ai->getIgnoredObstacleID() || ( !parkedByFlag() && ( ra3ParkedAirfieldOf( goalObj ) != nullptr ||
		ra3DisabledHarvesterDockOf( goalObj ) != nullptr ) ) ) )
		return FALSE;
	RA3Pathfinder *grid = RA3Pathfinder::get();
	if ( isSentOffMap( ai, *place ) )
		return FALSE;
	if ( !RA3Push::goalAdjust23Nearest() || !grid->adjustGoalNearestRA3( obj, ai->getPathfindLocoProps(), place, TRUE ) )
		grid->adjustGoalRA3v23( obj, place );
	return TRUE;
}
/// it goes to that place from then on
static void pickAtStart( State *state, const Object *goalObj )
{
	StateMachine *machine = state->getMachine();
	AIUpdateInterface *ai = state->getMachineOwner()->getAI();
	const Coord3D told = *SageStateKernel::point( *machine );
	Coord3D place = told;
	if ( !pickPlace( state, goalObj, &place ) )
		return;
	machine->setGoalPosition( &place );
	if ( SageMachine *root = dynamic_cast<SageMachine *>( ai->getRootStateMachine() ) )
		root->setRA3LastAdjust( told, place );
}
StateReturnType startMove( State *state )
{
	const Object *goalObj = state->getMachineGoalObject();
	if ( goalObj != nullptr )
		state->getMachine()->setGoalPosition( goalObj->getPosition() );
	// CSE_RA3_PICK_AT_START_OLD=1: 85 picks it, as before
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_PICK_AT_START_OLD") ) )
		pickAtStart( state, goalObj );
	Object *obj = state->getMachineOwner();
	RA3AttachUpdate::ra3StartMove( obj );
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr || !ai->hasCurLocomotor() )
		return STATE_SUCCESS;
	static const Int nextReverse = ra3Status( "NEXT_MOVE_IS_REVERSE" );
	if ( nextReverse >= 0 && RA3WeaponStatuses::isOn( obj, nextReverse ) )
	{
		RA3WeaponStatuses::set( obj, "NEXT_MOVE_IS_REVERSE", FALSE );
		RA3AIUpdateInterface::fromAI(ai)->setRA3ReverseMove( TRUE );
	}
	else
		RA3AIUpdateInterface::fromAI(ai)->setRA3ReverseMove( FALSE );
	return STATE_SUCCESS;
}

/// 83 UnitAIStartMoveState (enter 820DB0, round 18 fsm_child.c 3976-4020, E1: the goal (6114D0: the goal object's
/// position, else the machine's point) into the machine's point (+44); with the object's status 50 NEXT_MOVE_IS_REVERSE
/// that is cleared and the locomotor's +164 (backwards) set, else +164 cleared; success. Update 7EF2A0: success). Ours:
/// startMove (F2 part 2: with the reverse flag). Gap: 6114D0's other cases (see 104)
class RA3StartMoveState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StartMoveState, "RA3StartMoveState" )
public:
	RA3StartMoveState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return startMove( this ); }
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3StartMoveState::~RA3StartMoveState() { }

/// 691A70 with 1.0 (7F7400's sample) on Generals' path: the point dist on along it from where obj is (as
/// RA3Mover::setPath: the first node is its cell's, so obj's position instead, then the optimized nodes; lengths in XY,
/// as 691A70's), past its end the last node. Not here, for nothing reaches them: 691A70's special nodes (its kinds 1 and 3: a node gets a waypoint's
/// number from the cell it was found on, and the cells' numbers are only ever written 0, 68A540, 6A7900; E2), and the sample it keeps (+44..52: written
/// anew before the mover reads it). With SlowTurnRadius 0 the new mover keeps the path's straight lines (6AD3A0), so the
/// point is the one the original samples on its own path. A path that was waited for begins where the unit was as it asked (RA3Mover::setPath), but 691A70
/// goes from the path's cursor (+36, +40), and 85's answer has put that beside the unit already (7F51E0 -> 69D770; ours ra3CursorToPlace): one that rolled on
/// meanwhile looks 1.0 on from there. CSE_RA3_TURN_FROM_CURSOR_OLD=1: from the path's head; it turned round to where it had asked and stood while it did.
/// CSE_RA3_TURN_FROM_ASKED_OLD=1: from where it is
Bool pointAlong( const Object *obj, Path *path, Real dist, Coord3D *out )
{
	PathNode *node = path->getFirstNode();
	if ( node == nullptr )
		return FALSE;
	Coord3D a = *obj->getPosition();
	const RA3AIUpdateInterface *asker = RA3AIUpdateInterface::of( obj );
	const Coord3D *asked = asker != nullptr && stateOf112( CSE_LOGIC_ENV("CSE_RA3_TURN_FROM_ASKED_OLD") ) ? asker->ra3PathFrom() : nullptr;
	if ( asked != nullptr && node->getPosition()->x == asked->x && node->getPosition()->y == asked->y )
	{
		if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_TURN_FROM_CURSOR_OLD") ) )
		{
			RA3Path::of( path )->ra3Lookahead( dist, *out );
			return TRUE;
		}
		a = *asked;
	}
	Real left = dist < 0.1f ? 0.1f : dist;
	for ( PathNode *next = node->getNextOptimized(); next; next = next->getNextOptimized() )
	{
		const Coord3D *b = next->getPosition();
		const Real dx = b->x - a.x, dy = b->y - a.y;
		const Real seg = (Real)sqrt( dx * dx + dy * dy );
		if ( seg >= left )
		{
			const Real f = left / seg;
			out->x = a.x + dx * f;
			out->y = a.y + dy * f;
			out->z = a.z + ( b->z - a.z ) * f;
			return TRUE;
		}
		left -= seg;
		a = *b;
	}
	*out = a;
	return TRUE;
}

/// 7F7400 (IDA round 19 fsm19.c 1549-1602, E1; the template's fields named by XSD's order, E3): the angle 37 turns to,
/// FLT_MAX when it does not turn. With a current locomotor (AI+540) whose template has ReorientIfTurnTooSharp (+390),
/// SlowTurnRadius 0 (6FAC70 with 0: its own value, the attribute modifier not applied; air19.c 3890-3910) and is not
/// WINGS (+100 != 4), and a path (AI+336): the point 1.0 on along the path (691A70, pointAlong), more than 0.01 from the
/// object (its square in 3D more than 0.0001): atan2 to it in XY, less pi (not brought back into range) when the
/// locomotor drives backwards (+164: ours the AI's reverse move, as 820DB0's)
Real pathAngle( Object *obj )
{
	RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
	if ( loco == nullptr )
		return FLT_MAX;
	const RA3LocomotorTemplate *t = loco->getLocomotorTemplate();
	const Bool wings = t->getRA3Appearance() >= 0 ? t->getRA3Appearance() == RA3_APP_WINGS : loco->getAppearance() == LOCO_WINGS;
	if ( !t->getRA3ReorientIfTurnTooSharp() || t->getRA3SlowTurnRadius() != 0.0f || wings )
		return FLT_MAX;
	Path *path = ra3Ai->getPath();
	Coord3D p;
	if ( path == nullptr || !pointAlong( obj, path, 1.0f, &p ) )
		return FLT_MAX;
	const Coord3D *at = obj->getPosition();
	const Real dx = p.x - at->x, dy = p.y - at->y, dz = p.z - at->z;
	if ( dz * dz + dy * dy + dx * dx <= 0.0001f )
		return FLT_MAX;
	const Real a = DETMATH_atan2( dy, dx );
	return ra3Ai->isRA3ReverseMove() ? a - PI : a;
}

/// 7F7530: while it still turns, the current locomotor's speed (+56) 0. Ours: the new mover's (RA3Mover's Locomotor +56)
/// when it moves this unit; else the old mover's, which the physics keeps (its speed on the ground 0)
void stopForTurn( Object *obj )
{
	RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( obj );
	RA3Locomotor *loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
	if ( loco == nullptr )
		return;
	RA3Mover *mover = ra3Ai->getRA3Mover();
	if ( mover && RA3Mover::handles( obj, loco ) )
		mover->getLoco().speed = 0.0f;
	else if ( PhysicsBehavior *physics = obj->getPhysics() )
		physics->scrubVelocity2D( 0.0f );
}

/// 37 UnitAIRotateToPathState (enter 7F7530, update 7EF130, cleanup 7EF190; success and failure both 86; its
/// conditions 7FDA00, no path, and in 803CB0 also 7FDEB0(201), to 83). F2 part 3 (IDA round 19 19.6.6.2 / 19.6.6.4,
/// fsm19.c 1516-1546 and 1468-1482, E1): the enter keeps the machine's angle (+84, in its own +32), makes the angle to
/// its path (7F7400, pathAngle; FLT_MAX: it does not turn, failure: on to 86 at once) the machine's (601890: not while
/// the machine is locked; still FLT_MAX after that: success), then a step of the turn (7EF080); while it still turns
/// the locomotor's speed is 0 (Locomotor +56, stopForTurn). The update: the step (7EF130; the speed left as it is). The
/// cleanup gives the machine its angle back (601890) for 87 and sets its own to 0. So only a locomotor with
/// ReorientIfTurnTooSharp, SlowTurnRadius 0 and not WINGS turns on the spot (Red Alert 3's data: most vehicles and
/// ships). CSE_RA3_ROTATE_PATH_OLD=1: success at once, as before
class RA3RotateToPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RotateToPathState, "RA3RotateToPathState" )
public:
	RA3RotateToPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_saved( 0.0f ) { }
	virtual StateReturnType onEnter() override
	{
		if ( rotatePathOld() )
			return STATE_SUCCESS;
		SageChildMachine *machine = childOf( this );
		m_saved = machine->getAngle();
		const Real a = pathAngle( getMachineOwner() );
		if ( a == FLT_MAX )
			return STATE_FAILURE;
		machine->setAngle( a );
		if ( machine->getAngle() == FLT_MAX )
			return STATE_SUCCESS;
		const StateReturnType r = rotateStep( this );
		if ( r == STATE_CONTINUE )
			stopForTurn( getMachineOwner() );
		return r;
	}
	virtual StateReturnType update() override { return rotatePathOld() ? STATE_SUCCESS : rotateStep( this ); }
	virtual void onExit( StateExitType status ) override
	{
		// (EXIT_RESET: the machine is being deleted, nothing to give back to)
		if ( rotatePathOld() || status == EXIT_RESET )
			return;
		childOf( this )->setAngle( m_saved );
		m_saved = 0.0f;
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	// version 2 (F2 part 3): the machine's angle it keeps
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 2;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		if ( version >= 2 )
			xfer->xferReal( &m_saved );
	}
	virtual void loadPostProcess() override { }
private:
	Real m_saved;	///< the machine's angle (+84) as it entered, given back as it leaves (7F7530 / 7EF190: its +32)
};
RA3RotateToPathState::~RA3RotateToPathState() { }

State *makeMoveOutOfTheWay( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitMoveOutOfTheWayState)( machine, def ); }
State *makeTimedIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3TimedIdleState)( machine, def ); }
State *makeGetMoveAway( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3GetMoveAwayFromPathState)( machine, def ); }
State *makeStartMove( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3StartMoveState)( machine, def ); }
State *makeRotateToPath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3RotateToPathState)( machine, def ); }
State *makeMoveOnPath( StateMachine *machine, const SageFsm::StateDef &def );	// (below RA3MoveToGoalOnPathState)

/// 7FDA00: the machine's owner has no path (AI+336)
Bool noPath( State *state, Int arg )
{
	const AIUpdateInterface *ai = state->getMachineOwner() ? state->getMachineOwner()->getAI() : nullptr;
	return ai != nullptr && ai->getPath() == nullptr;
}
const SageFsm::CondDef NO_PATH_CONDS[] = { { &noPath, (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "no path" } };

/// 803120 MoveOutOfTheWayStateMachine (state_defs.tsv b1, the original's order: 8 the default)
const SageFsm::StateDef MOVE_OUT_OF_THE_WAY_ROWS[] =
{
	{ 8,  "UnitAITimedIdleState",           &makeTimedIdle,    1, 85, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAIGetMoveAwayFromPathState", &makeGetMoveAway,  0, 83, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 83, "UnitAIStartMoveState",           &makeStartMove,    0, 37, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 37, "UnitAIRotateToPathState",        &makeRotateToPath, 0, 86, 86, NO_PATH_CONDS, 1, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",          &makeMoveOnPath,   0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, NO_PATH_CONDS, 1, nullptr, 0 },
};
const SageFsm::MachineDef MOVE_OUT_OF_THE_WAY_MACHINE =
{
	"MoveOutOfTheWayStateMachine", 0x803120, MOVE_OUT_OF_THE_WAY_ROWS,
	(UnsignedShort)( sizeof(MOVE_OUT_OF_THE_WAY_ROWS) / sizeof(MOVE_OUT_OF_THE_WAY_ROWS[0]) )
};

//-------------------------------------------------------------------------------------------------
// (rules 4, F2 part 1) the move: 1 UnitAIMoveToGoalState and its child, 803CB0 MoveToGoalStateMachine (IDA round 17 b1
// state_defs.tsv and 17.2.1, E2; the callbacks: round 17 fresh run b123 yield.c and round 18 b1234 fsm_child.c, E1).
// Mode 7 only (UNIT_ROOT)
//-------------------------------------------------------------------------------------------------

/// 1 UnitAIMoveToGoalState (mode 7, 810BD0: success and failure 0; enter 7F6D00, update 7F49B0, cleanup 7F6D30). The
/// enter (fsm_child.c 936-990, E1) builds 803CB0 (the factory 803E90), gives it the root's goal (609A70: the point +44,
/// a second point +72 with its flag +68, the angle +84, +124) and starts it at its first state (104); the update runs it.
/// The cleanup (998-1027, E1) drops the child, then with the object's status 157 (RESET_GOAL_POSITION; round 18: the
/// ObjectStatus bits are XSD's order) only clears that, else sets the AI's path to none (70D440 with the empty
/// reference) and calls 6D9320 (the move ended: AI+1080 1, +1081 0, as friend_endingMove; +496 and +324 0). Ours: the
/// goal object and position (SageState::prepareChild); AI392 set to 0 first (it is 0 there: who writes it clears it as it ends); the cleanup as the original
/// (destroyPath, which also clears the locomotor's goal; friend_endingMove). F2 part 3: the angle (+84) is the order's
/// facing (prepareChild; see 87), and the facing is taken off the AI as 1 ends. Gaps: the second point and +124 (we
/// carry none); 6D9320 (IDA round 19 fsm19.c 1499-1513, E1) also sets AI+496 and AI+324 to 0: which of ours they are is
/// not known (not written; round 20)
extern const SageFsm::MachineDef RAU_GUARD_OBJECT_MACHINE;
extern const SageFsm::MachineDef HELI_BOARD_MACHINE;
extern const SageFsm::MachineDef ENTER54_MACHINE;
extern const SageFsm::MachineDef ENTER54_WAIT_MACHINE;
/// 803EC0's walk to what is to be entered (609A70, 6114D0, E1; the trace r31 T3, E3: five men told into one Riptide, five goals next to each other,
/// (1510, 1970), (1530, 1970), (1510, 1990) ..): its machine has the point alone, so the end is picked as any move's, the thing entered passed
/// over but not the others' places. With the object 6114D0 leaves the point as it is: that is 15's move after it (8022B0, +124 0), where it stands.
/// CSE_RA3_ENTER_SPREAD_OLD=1: all to the middle, as before
static Bool spreadsToEnter( const SageFsm::MachineDef *parent )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENTER_SPREAD_OLD");
	return ( parent == &ENTER54_MACHINE || parent == &ENTER54_WAIT_MACHINE ) && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame()
		&& !( old != nullptr && old[0] == '1' );
}
class RA3UnitMoveToGoalState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitMoveToGoalState, "RA3UnitMoveToGoalState" )
public:
	RA3UnitMoveToGoalState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		// (F2 part 2) AI392 (the way on past the path's end, 7F6940) 0: nobody in 803CB0 writes it, the
		// original's writers (8026D0's 83 ...) clear it in their cleanup (7F5C30); Generals' neutral states do not
		if ( AIUpdateInterface *ai = getMachineOwner()->getAI() )
			ai->setPathExtraDistance( 0 );
		if ( getDef().origClass != nullptr && strcmp( getDef().origClass, "UnitAIMoveToGuardGoalState" ) == 0 && stateOf112( CSE_LOGIC_ENV("CSE_RA3_GUARD_REVERSE_OLD") ) )
			backUpToGuard();
		return enterChild();
	}
	/// (7FF410, E1) back to the place it guards: with that behind it, and its facing there not away from the one it has, a CanReverseMove one that does
	/// not fly backs up. CSE_RA3_GUARD_REVERSE_OLD=1: it turns round
	void backUpToGuard()
	{
		Object *obj = getMachineOwner();
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
		const SageChildMachine *machine = dynamic_cast<const SageChildMachine *>( getMachine() );
		if ( loco == nullptr || machine == nullptr || machine->getAngle() == FLT_MAX || !loco->ra3CanReverseMove() ||
			( loco->getLegalSurfaces() & LOCOMOTORSURFACE_AIR ) != 0 )
			return;
		const Coord3D *at = obj->getPosition(), *to = getMachineGoalPosition(), *facing = obj->getUnitDirectionVector2D();
		if ( ( to->x - at->x ) * facing->x + ( to->y - at->y ) * facing->y < 0.0f &&
			DETMATH_cosf( machine->getAngle() ) * facing->x + DETMATH_sinf( machine->getAngle() ) * facing->y > 0.0f )
			RA3WeaponStatuses::set( obj, "NEXT_MOVE_IS_REVERSE", TRUE );
	}
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override
	{
		releaseChild();
		Object *obj = getMachineOwner();
		// (F2 part 3, ours) the order's facing was this move's (its 87's): off the AI, which would else turn to it once
		// idle as well (CSE_RA3_ROTATE_ANGLE_OLD=1: it does, as before)
		if ( !rotateAngleOld() && obj->getAI() )
			RA3AIUpdateInterface::fromAI(obj->getAI())->clearRA3FinalFacing();
		if ( leavesGoal( obj ) )
			return;
		static const Int resetGoal = ra3Status( "RESET_GOAL_POSITION" );
		if ( resetGoal >= 0 && RA3WeaponStatuses::isOn( obj, resetGoal ) )
		{
			RA3WeaponStatuses::set( obj, "RESET_GOAL_POSITION", FALSE );
			return;
		}
		AIUpdateInterface *ai = obj->getAI();
		if ( ai )
		{
			ai->destroyPath();
			ai->friend_endingMove();
			RA3AIUpdateInterface::fromAI(ai)->ra3MoveEndDropped();
		}
	}
	/** JetAIMoveToGoalState (C541C8) is a class of its own: its cleanup 7F73C0 only drops the child (E1), it leaves the path, the locomotor's goal
		and status 157 as they are. When the child has flown a way, its 86 has let them go already (802FD0). When it only took off (1002, then 104:
		it is there), the point above that 1002 gave stays the goal (+548 = 2) and it hangs there, not turning: a drone its master makes
		(E3: test18-1 f7172 to f9301, test21 S2, r31 M3 1405). CSE_RA3_MOVE86_DROP_OLD=1: a way our 86 has kept (on the ground) goes here.
		CSE_RA3_JET_MOVE_EXIT_OLD=1: all as 7F6D30, the ground units', so it circles */
	Bool leavesGoal( const Object *obj ) const
	{
		if ( getDef().origClass == nullptr || strcmp( getDef().origClass, "JetAIMoveToGoalState" ) != 0 || !stateOf112( CSE_LOGIC_ENV("CSE_RA3_JET_MOVE_EXIT_OLD") ) )
			return false;
		const AIUpdateInterface *ai = obj->getAI();
		return ai == nullptr || RA3AIUpdateInterface::ra3Move86DropsOn() || !ai->isLocomotorGoalOnPath() ||
			RA3WeaponStatuses::isOn( obj, "RESET_GOAL_POSITION" );
	}
protected:
	/// 609A70 (round 18 fsm_child.c 958-990, E1): the root's goal into the child (not when the child is locked): ours
	/// the goal object and position, and (F2 part 3) the angle (+84): the order's facing when the AI has one, else
	/// FLT_MAX as the child was made (60D7C0). Our facing order writes it just after the move began (after this): 87
	/// takes it then
	virtual void prepareChild( SageChildMachine *child ) override
	{
		SageState::prepareChild( child );
		// (F3) inside another child machine (81FCC0's 86): that machine's angle (609A70 copies its parent's +84; the
		// attack machines' is none, Goal_setPoint's FLT_MAX), not the move order's
		if ( const SageChildMachine *parent = dynamic_cast<const SageChildMachine *>( getMachine() ) )
		{
			// (Uprising 0x6156B0: the point only, not the object: a guard walks to its place by what it guards)
			// (609A70, E1: the point, the second point, the angle and +124, never the object: 68's point is not where its passenger stands)
			// (609A70 has four callers, 7F6D00, 7FF410, 801ED0 and 81F990, E2: no move is given it.) CSE_RA3_NESTED_MOVE_OBJECT_OLD=1: these machines' alone
			// are not. Ours: a parked aircraft and a broken miner at its dock are still told by it (ra3EnterAirfieldAdjust)
			const Object *told = child->goalObject();
			const Bool parked = !parkedByFlag() && told != nullptr && ( ra3ParkedAirfieldOf( told ) != nullptr || ra3DisabledHarvesterDockOf( told ) != nullptr );
			if ( parent->getDef() == &RAU_GUARD_OBJECT_MACHINE || parent->getDef() == &HELI_BOARD_MACHINE || spreadsToEnter( parent->getDef() ) ||
				( !parked && stateOf112( CSE_LOGIC_ENV("CSE_RA3_NESTED_MOVE_OBJECT_OLD") ) ) )
				child->setGoalObject( nullptr );
			child->setAngle( parent->getAngle() );
			// (SG2, MAYADJUST) 609A70 copies the machine's +124 too (7FF410: the guard's 0 into its move)
			if ( mayAdjustOn() && ( parent->getFlags() & CHILD_NO_PICK ) != 0 )
				child->setFlags( child->getFlags() | CHILD_NO_PICK );
			return;
		}
		// (609A70, E1: the root's too gives its point alone) CSE_RA3_MOVE_CHILD_OBJECT_OLD=1: its object as well
		if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_MOVE_CHILD_OBJECT_OLD") ) )
			child->setGoalObject( nullptr );
		// CustomSageEngine (rules 4, E218-SPOT 12-08, 10'-c SPOT124; 81F990's +124 = 0 with a spot found, 609A70's copy, E1) an ability's walk to its
		// approach spot (RA3Orders::givingAbilitySpot: RA3SpecialAbilityUpdate::ra3Walk, CSE_RA3_ABILITY_SPOT_NOADJUST_OLD unset): its
		// goal claimed where the spot is, not moved off another's claim (pickBarred: 104 / 85)
		if ( mayAdjustOn() && RA3Orders::givingAbilitySpot() )
			child->setFlags( child->getFlags() | CHILD_NO_PICK );
		Real facing;
		const AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( !rotateAngleOld() && ai && RA3AIUpdateInterface::fromAI(ai)->getRA3FinalFacing( &facing ) )
			child->setAngle( facing );
	}
};
RA3UnitMoveToGoalState::~RA3UnitMoveToGoalState() { }

/// 104 UnitAIAttemptSkipMoveState (enter 7F4C20, round 17 fresh run b123 yield.c 1124-1150, E1; update 7EF2A0: success;
/// 17.1.3.9): the goal (6114D0: the goal object's position, else the machine's point) nearer in XY than the AI settings'
/// SkipMoveMinDistance (CE9808 +128: UnitAISettings, SDK default 10; strictly nearer) clears the object's status 50
/// (NEXT_MOVE_IS_REVERSE) and succeeds (to 87: no move), else fails (to 83). Gaps: 6114D0's other cases (the goal
/// object's point only when its +220 matches the AI's, a flag of 71B740 may move the point). (rules 4, the dock package) 6114D0
/// adjusts the machine's point (6ACF10) when the +124 is set (6FBFD0) and 6D9BC0 does not take it (r20 f2rest.c 3385-3445): the
/// test reads the adjusted point, picked anew (pickPlace) and not kept. CSE_RA3_PICK_ALWAYS_OLD=1: no goal object and the +124 set,
/// the point 85 last adjusted this one to (the root machine's, setRA3LastAdjust); CSE_RA3_SKIPMOVE_SNAP_OLD=1 with it: the machine's point
class RA3AttemptSkipMoveState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AttemptSkipMoveState, "RA3AttemptSkipMoveState" )
public:
	RA3AttemptSkipMoveState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		const Object *obj = getMachineOwner();
		const Object *goalObj = getMachineGoalObject();
		const Coord3D *goal = goalObj ? goalObj->getPosition() : getMachineGoalPosition();
		const Real skip = SageUnitAISettings::get().m_skipMoveMinDistance;
		if ( pickAlways() )
		{
			Coord3D place = *goal;
			(void)pickPlace( this, goalObj, &place );
			const Real py = place.y - obj->getPosition()->y, px = place.x - obj->getPosition()->x;
			if ( skip * skip <= py * py + px * px )
				return STATE_FAILURE;
			if ( RA3WeaponStatuses::isOn( obj, "NEXT_MOVE_IS_REVERSE" ) )
				RA3WeaponStatuses::set( const_cast<Object *>( obj ), "NEXT_MOVE_IS_REVERSE", FALSE );
			return STATE_SUCCESS;
		}
		Coord3D adjusted;
		// (6114D0, E1: an object's place is moved as well, if it is not the one ignored) CSE_RA3_SKIP_OBJECT_OLD=1: only a point
		const AIUpdateInterface *its = getMachineOwner()->getAI();
		const Bool moved = goalObj == nullptr || ( its != nullptr && goalObj->getID() != its->getIgnoredObstacleID() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_SKIP_OBJECT_OLD") ) );
		if ( moved && !noAdjust( this ) && !skipMoveSnapOld() && its != nullptr )
		{
			const SageMachine *root = dynamic_cast<const SageMachine *>( getMachineOwner()->getAI()->getRootStateMachine() );
			if ( root && root->getRA3LastAdjust( *goal, adjusted ) )
				goal = &adjusted;
		}
		// (SG2, MAYADJUST) the machine's +124 0, PARACHUTING or leaving: 6114D0 picks nothing (6FBFD0 false), the point as it is
		if ( goal == &adjusted && pickBarred( this ) )
			goal = getMachineGoalPosition();
		const Real dy = goal->y - obj->getPosition()->y;
		const Real dx = goal->x - obj->getPosition()->x;
		if ( skip * skip <= dy * dy + dx * dx )
			return STATE_FAILURE;
		if ( goal == &adjusted )
		{
			const Real ry = getMachineGoalPosition()->y - obj->getPosition()->y;
			const Real rx = getMachineGoalPosition()->x - obj->getPosition()->x;
			if ( skip * skip <= ry * ry + rx * rx )
				PerfStats::count( PerfStats::CNT_SKIP_ADJUSTED );	// -perfReport (reads only)
		}
		static const Int nextReverse = ra3Status( "NEXT_MOVE_IS_REVERSE" );
		if ( nextReverse >= 0 && RA3WeaponStatuses::isOn( obj, nextReverse ) )
			RA3WeaponStatuses::set( const_cast<Object *>( obj ), "NEXT_MOVE_IS_REVERSE", FALSE );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3AttemptSkipMoveState::~RA3AttemptSkipMoveState() { }

/// CustomSageEngine (rules 4, E181 12-06, the aircraft move package H-8; CSE_RA3_AIR_GOAL20_OLD, with CSE_RA3_HOVER_FLY_MOVER_OLD unset;
/// t47q-a, E3: nine of the ten ends' coordinates, (767.24, 998.71) -> (761, 1001), (969.37, 990.81) -> (961, 1001), the rally point
/// (768.78, 931.95) -> (761, 941) ...) a HOVER flier's move (RA3Mover::hoverFlyOn) ends on 20 round(x / 20) + 1, 20 round(y / 20) + 1
/// of the point asked. (E266 12-16, a comment; R52TA-10, r52_result_TA 4-3, E3 + E2: the end that went a cell off, (953.62, 1093.6) ->
/// (981, 1101), was another aircraft's goal claim on the start cell and 693A00's spiral: replaced, the pick and the claim
/// are ra3AirGoalPick's below; this is its start point for an even count (20 k + 1), and all of it with CSE_RA3_AIR_GOAL_SPREAD_OLD=1)
static Bool ra3AirGoal20( Object *obj, AIUpdateInterface *ai, Coord3D *goal )
{
	if ( CSE_LOGIC_ENV("CSE_RA3_AIR_GOAL20_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_GOAL20_OLD")[0] == '1' )
		return FALSE;
	const Bool airMoverOld = CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD")[0] == '1';
	const RA3Locomotor *loco = ai != nullptr ? RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() : nullptr;
	const Bool excludeDrone = RA3Mover::droneHoverMoverOn( obj, loco ) &&
		( airMoverOld || ( obj != nullptr && obj->isKindOf( KINDOF_DRONE ) ) );
	if ( ai == nullptr || !RA3Mover::hoverFlyOn( obj, loco ) || excludeDrone )
		return FALSE;
	goal->x = 20.0f * floorf( goal->x / 20.0f + 0.5f ) + 1.0f;
	goal->y = 20.0f * floorf( goal->y / 20.0f + 0.5f ) + 1.0f;
	return TRUE;
}

/// (6114D0, E1) what flies goes off the map when a script tells it to, as anything else does. CSE_RA3_AIR_OFFMAP_OLD=1: to the map's edge, as before
static Bool airLeavesMap() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_AIR_OFFMAP_OLD") ); }

/// CustomSageEngine (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD; R52TA-10 / -12, r52_result_TA 4; RA3Pathfinder::ra3AirGoalSpread
/// has the rule) 85's goal of a HOVER flier: snapped as before (ra3AirGoal20); when the move may pick (mayPick: the destination may be
/// adjusted and the machine's +124 is on, 6FBFD0: not 8 / 93, not the guard's way home) the asked point goes through the aircraft's
/// spiral and the cell found is claimed (*claimed: 85 keeps that claim when the path is there). Returns ra3AirGoal20's answer (the
/// point is the air rule's: ours does not adjust it). The winged ones: not here (R52TA-11: E1 / E2, no recording of a winged move).
/// CSE_RA3_AIR_GOAL_SPREAD_OLD=1: ra3AirGoal20 alone, as before
static Bool ra3AirGoalPick( Object *obj, AIUpdateInterface *ai, Coord3D *goal, Bool mayPick, Bool *claimed )
{
	*claimed = FALSE;
	const Coord3D asked = *goal;
	if ( !ra3AirGoal20( obj, ai, goal ) )
		return FALSE;
	if ( !mayPick && pickAlways() )
	{
		*goal = asked;		// (6114D0: one that may not pick goes to the very place)
		return TRUE;
	}
	if ( mayPick && RA3Pathfinder::ra3AirGoalSpreadOn() )
	{
		// (the asked point, not the snapped one: an odd count's start cell is trunc(x / 20), rule 2)
		Coord3D p = asked;
		if ( RA3Pathfinder::get()->ra3AirGoalSpread( obj, &p ) )
		{
			goal->x = p.x;
			goal->y = p.y;
			*claimed = TRUE;
		}
	}
	return TRUE;
}

/// CustomSageEngine (rules 4, E266 12-16, the fifth cycle's no. 2: ENTER_AIRFIELD; R52TA-7, r52_result_TA 3-3: 7F5850, E2 7F5863-7F58A0, 15's
/// enter 8022B0 calls it 8022E9-8022F3; t52a p45, E3: three enters of a parked Century Bomber, the land airfield 996 twice and the
/// water airfield 1055, 12 of 12 infantry in) the object 15's path ignores: the goal is an AIRCRAFT (KindOf 14) with status 173
/// PARKED_AT_AIRFIELD whose own AI's goal is an AIRFIELD (KindOf 36) -> that airfield; else the goal itself. The airfield's block is
/// structure cells (type 4) all over, the pads too (cells 6320 / 6752, E3): only with the airfield ignored does the straight way to
/// the aircraft's centre pass. Ours: status 173 the derived one, the airfield the aircraft's producer (RA3JetAIUpdate::isParkedAt's
/// own reading; the same as "its AI's goal object": a parked aircraft's root is 54 with the airfield its goal, E3 1007).
/// Not here: 7F5850's other branch (a disabled HARVESTER whose goal is a REFINERY (131) or an ore node (159): E2, no recording, not
/// in the plan). CSE_RA3_ENTER_AIRFIELD_OLD=1: the goal itself, as before
static Bool ra3EnterAirfieldOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_ENTER_AIRFIELD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}
static Bool ra3EnterAirfieldRouteOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_ENTER_AIRFIELD_ROUTE_OLD");
	return ra3EnterAirfieldOn() && !( v != nullptr && v[0] == '1' );
}
static Object *ra3ParkedAirfieldOf( const Object *goal )
{
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	if ( goal == nullptr || !ra3EnterAirfieldOn() || !goal->isKindOf( KINDOF_AIRCRAFT ) || parked < 0 || !RA3WeaponStatuses::isOn( goal, parked ) )
		return nullptr;
	if ( ra3EnterAirfieldRouteOn() )
	{
		AIUpdateInterface *goalAI = const_cast<Object *>( goal )->getAI();
		StateMachine *sm = goalAI != nullptr ? goalAI->getRootStateMachine() : nullptr;
		Object *af = sm != nullptr ? sm->getGoalObject() : nullptr;
		if ( af != nullptr && ( af->isKindOf( KINDOF_FS_AIRFIELD ) ||
			( TheSageAssetManager != nullptr && TheSageAssetManager->gameObjectKindOf( af->getTemplate()->getName().str(), "AIRFIELD" ) ) ) )
			return af;
	}
	// (7F5850, E1 + E2) nothing else. Nobody can tell: 173 is 1011's alone (727CF0 is called by 7F3730 only), and 1011 is only ever in 54's machine, whose
	// goal is the airfield. CSE_RA3_PARKED_PRODUCER_OLD=1: the airfield that made it
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_PARKED_PRODUCER_OLD") ) )
		return nullptr;
	return TheGameLogic->findObjectByID( goal->getProducerID() );
}
/// CustomSageEngine (rules 4, Route 1 R1-4 12-19: ENTER_DISABLED_HARVESTER; E266-D2, 7F5850 lines 499-516 + 6D9B20 + 8022B0, E2)
/// 7F5850's second branch: goal is a disabled HARVESTER (*(goal+620) != 0) whose AI machine goal object is a REFINERY (131) or
/// ORE_NODE (159) -> 15 ignores that refinery / ore node and keeps the harvester's point unadjusted (+124 = 0). =1: HEAD
static Bool ra3EnterDisabledHarvesterOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_ENTER_DISABLED_HARVESTER_OLD");
	return ra3EnterAirfieldOn() && !( v != nullptr && v[0] == '1' );
}
static Object *ra3DisabledHarvesterDockOf( const Object *goal )
{
	if ( goal == nullptr || !ra3EnterDisabledHarvesterOn() || !goal->isKindOf( KINDOF_HARVESTER ) || !goal->isDisabled() )
		return nullptr;
	AIUpdateInterface *goalAI = const_cast<Object *>( goal )->getAI();
	StateMachine *sm = goalAI != nullptr ? goalAI->getRootStateMachine() : nullptr;
	Object *dock = sm != nullptr ? sm->getGoalObject() : nullptr;
	if ( dock == nullptr )
		return nullptr;
	const Bool isOreNode = RA3GameObjectTemplate::of(dock->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_ORE_NODE );
	const Bool isRefinery = dock->isKindOf( KINDOF_FS_SUPPLY_DROPZONE ) ||
		( TheSageAssetManager != nullptr && TheSageAssetManager->gameObjectKindOf( dock->getTemplate()->getName().str(), "REFINERY" ) );
	return ( isRefinery || isOreNode ) ? dock : nullptr;
}
/// (E266 12-16, ENTER_AIRFIELD; Route 1 R1-4 ENTER_DISABLED_HARVESTER) 7F5850: what 15 has its path ignore for this goal
static Object *ra3EnterIgnored( Object *goal )
{
	if ( Object *airfield = ra3ParkedAirfieldOf( goal ) )
		return airfield;
	if ( Object *dock = ra3DisabledHarvesterDockOf( goal ) )
		return dock;
	return goal;
}
/// (E266 12-16, ENTER_AIRFIELD; Route 1 R1-4 ENTER_DISABLED_HARVESTER) 85's "the goal object is the ignored one: the point as it is"
static void ra3EnterAirfieldAdjust( const AIUpdateInterface *ai, const Object *goalObj, Bool &adjust )
{
	if ( parkedByFlag() )
		return;
	const Object *ignored = ra3ParkedAirfieldOf( goalObj );
	if ( ignored == nullptr )
		ignored = ra3DisabledHarvesterDockOf( goalObj );
	if ( ignored != nullptr && ai->getIgnoredObstacleID() == ignored->getID() )
		adjust = FALSE;
}

/// 85 UnitAICreatePathState (803CB0's; enter 801F90, update 801FE0 -> 7F51E0, cleanup 7EE810; round 18 fsm_child.c
/// 4847-4995, E1). The enter puts the machine's point through 6DD230 (the object's +268, with 6DD310's value: not known)
/// and asks the AI for a path there (7A9580: the point into AI+360, its offset from the second point (or from itself)
/// into AI+372, AI+356 and AI+1076 cleared, then 7A9510), then answers as the update, 7F51E0: while the AI waits for its
/// path (AI+1072) 0, no path (AI+336, or no first node) failure, else success (the path's start moved to the object
/// when it is not there). The cleanup sets AI+396 to 1.0 (how many cells more an attack's search may look at, 7EE790 and 68A720:
/// ours goes with the request itself). The place is 83's (6114D0, pickPlace); here it is claimed (6DD230: updateGoalOfOrder) and
/// the way asked for (7A9580: AIUpdateInterface::requestPath and friend_startingMove:
/// its blocked counts cleared, for 7A9580's AI+356 / AI+1076; without it a unit blocked head-on asked its path as
/// "blocked and stuck" and got none, t12_head); the waiting and the answer as 7F51E0 (our paths start at the object).
/// (F2 part 2) With the path there, the claimed destination moves to its end (or, not adjusted, goes): Generals' move did
/// that in its first update, 86 has none now. Gap: 7EE810
class RA3CreatePathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CreatePathState, "RA3CreatePathState" )
public:
	RA3CreatePathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_adjust( FALSE ), m_airClaim( FALSE ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr )
			return STATE_FAILURE;
		Coord3D goal = *getMachineGoalPosition();
		Bool adjust = !obj->testStatus( OBJECT_STATUS_PARACHUTING ) && ai->isAllowedToAdjustDestination();
		const Object *goalObj = getMachineGoalObject();
		if ( goalObj && goalObj->getID() == ai->getIgnoredObstacleID() )
			adjust = FALSE;
		// CustomSageEngine (rules 4, E266 12-16, the fifth cycle's no. 2: ENTER_AIRFIELD; R52TA-7) the two moves to an aircraft parked at its
		// airfield (ra3EnterAirfieldAdjust): 15's move, the airfield the ignored object, is not adjusted either
		ra3EnterAirfieldAdjust( ai, goalObj, adjust );
		if ( const RA3Locomotor *ra3Loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
			if ( ra3Loco->isUltraAccurate() )
				adjust = FALSE;
		// (rules 4, the dock package W2) the dock's move to bone 1 / 2: the +124 cleared (6FBFD0 false, so 6114D0 keeps the
		// point): the bone's own point (T4, E3: DockAction / DockEnd as they are, DockStart and the line snapped)
		if ( noAdjust( this ) )
			adjust = FALSE;
		// (F2 part 2) 8026D0's and 802830's 85 (param 1): only at the path's last point (no way on past it, AI392 0) and
		// on the ground, as Generals' AIFollowPathState / AIFollowWaypointPathState (6DD230's own rule not known)
		if ( getDef().param == 1 && ( ai->getPathExtraDistance() != 0.0f || !ai->isDoingGroundMovement() ) )
			adjust = FALSE;
		const Bool pickOff = pickBarred( this );	// (SG2, MAYADJUST: the machine's +124 0, 8 / 93: 6FBFD0)
		// CustomSageEngine (rules 4, E181 12-06, the aircraft move package H-8) a HOVER flier's move: its end on the 20-unit points
		// (ra3AirGoal20), not adjusted by ours
		// CustomSageEngine (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD; R52TA-10 / -12) and picked by the aircraft's spiral and
		// claimed when this move may pick (ra3AirGoalPick; as the block below: adjust, not RIDER8, the +124 on)
		Bool airClaim = FALSE;
		if ( getDef().param == 0
			&& ra3AirGoalPick( obj, ai, &goal, adjust && !pickOff && !obj->testStatus( OBJECT_STATUS_RIDER8 ) && !( airLeavesMap() && isSentOffMap( ai, goal ) ), &airClaim ) )
			adjust = FALSE;
		if ( adjust && !obj->testStatus( OBJECT_STATUS_RIDER8 ) )
		{
			// (rules 4, IDA round 23 23.2.4, E1: 83's enter 820DB0 -> 6114D0 -> 6ACF10 alone; 85's own enter only claims) the
			// original's 6ACF10 as round 23 reads it (RA3Pathfinder::adjustGoalRA3v23: 69FCF0's test, ExtraCrushLevels);
			// 690F20 first (test16-1, E3; CSE_RA3_GOAL_ADJUST23_NEAREST_OLD=1: 6ACF10 alone); CSE_RA3_GOAL_ADJUST23_OLD=1: as
			// before (below)
			// (SG2, MAYADJUST) the machine's +124 0 (the guard's way home, 7F62C0): 6114D0 neither picks nor calls 6ACF10; claimed
			// where it is (85's own claim, 801F90)
			if ( !pickOff && !pickAlways() )	// (801F90, E1: 83 has picked)
			{
			if ( RA3Push::goalAdjust23( obj ) )
			{
				if ( !RA3Push::goalAdjust23Nearest() || !RA3Pathfinder::get()->adjustGoalNearestRA3( obj, ai->getPathfindLocoProps(), &goal, TRUE ) )	// (c50: 6114D0's, pick)
					RA3Pathfinder::get()->adjustGoalRA3v23( obj, &goal );
			}
			// (rules 4, M3 commit D2; IDA round 21 B D-4, E1) with the push: the original's goal adjust 6ACF10 (3 x 3 cells,
			// never fails: RA3Pathfinder::adjustGoalRA3); CSE_RA3_GOAL_ADJUST_OLD=1: Generals' spiral, as before
			else if ( RA3Push::goalAdjust3x3( obj ) )
				RA3Pathfinder::get()->adjustGoalRA3( obj, &goal );
			else if ( !TheAI->pathfinder()->adjustDestination( obj, ai->getPathfindLocoProps(), &goal ) )
				TheAI->pathfinder()->snapClosestGoalPosition( obj, &goal );
			}	// (SG2: !pickOff)
			RA3Pathfinder::get()->updateGoalOfOrder( obj, &goal, TheTerrainLogic->getLayerForDestination( &goal ) );
			// (rules 4, the dock package) remembered for 104's skip test (6114D0's pick): this point went there
			if ( !pickOff )	// (SG2: nothing adjusted, nothing remembered)
			if ( !skipMoveSnapOld() )
				if ( SageMachine *root = dynamic_cast<SageMachine *>( ai->getRootStateMachine() ) )
					if ( goal.x != getMachineGoalPosition()->x || goal.y != getMachineGoalPosition()->y || !stateOf112( CSE_LOGIC_ENV("CSE_RA3_PICK_AT_START_OLD") ) )	// (83 did)
						root->setRA3LastAdjust( *getMachineGoalPosition(), goal );
			// (820DB0, E1: 83 leaves the place it picked in the machine's point; ours picks here) CSE_RA3_MOVE_POINT_KEPT_OLD=1: the point stays as told
			SageChildMachine *own = dynamic_cast<SageChildMachine *>( getMachine() );
			if ( !pickOff && own != nullptr && stateOf112( CSE_LOGIC_ENV("CSE_RA3_MOVE_POINT_KEPT_OLD") ) )
				own->setGoalPosition( &goal );
		}
		else if ( !airClaim && claimsAlways() )
			RA3Pathfinder::get()->updateGoalOfOrder( obj, &goal, TheTerrainLogic->getLayerForDestination( &goal ) );
		PerfStats::count( PerfStats::CNT_REQ_CREATE85 );	// (e14_s56) -perfReport (reads only)
		ai->requestPath( &goal, adjust, !pickOff );	// (SG2: the +124, MAYADJUST)
		ai->friend_startingMove();
		m_adjust = adjust;
		m_airClaim = airClaim;	// (E266 12-16, AIR_GOAL_SPREAD)
		return answer();
	}
	virtual StateReturnType update() override { return answer(); }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		// 2: (F2 part 2) whether the destination was adjusted
		// 3: (E266 12-16, AIR_GOAL_SPREAD) whether the air goal's claim was made (kept when the path is there)
		XferVersion currentVersion = 3;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		if ( version >= 2 )
			xfer->xferBool( &m_adjust );
		if ( version >= 3 )
			xfer->xferBool( &m_airClaim );
		else
			m_airClaim = FALSE;
	}
	virtual void loadPostProcess() override { }
private:
	/// (801F90 -> 6DD230, 7F51E0, 70D310, E1) where it goes is claimed as it asks for the way, picked or not, and nothing gives that back when the way is
	/// there: its end takes its place if it gets there. CSE_RA3_CREATE_CLAIM_OLD=1: only one that was picked, any other given back then, as before
	static Bool claimsAlways() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_CREATE_CLAIM_OLD") ) && !Sage::tiberiumGame(); }

	/// 7F51E0
	StateReturnType answer()
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr )
			return STATE_FAILURE;
		if ( ai->isWaitingForPath() )
			return STATE_CONTINUE;
		Path *path = ai->getPath();
		if ( path == nullptr )
			return STATE_FAILURE;
		RA3AIUpdateInterface::fromAI(ai)->ra3CursorToPlace();
		// CustomSageEngine (P0-5 path cap, rules 4): a partial path moves no claim (70D310: 6988B0 false)
		if ( RA3AIUpdateInterface::fromAI(ai)->ra3PathPartial() )
		{
		}
		// (70D310, E1) a whole path's end is claimed as it comes, whoever goes there. CSE_RA3_PICK_ALWAYS_OLD=1: only a place picked here
		else if ( ( m_adjust || ( pickAlways() && claimsAlways() && !m_airClaim ) ) && path->getLastNode() )
			RA3Pathfinder::get()->updateGoalOfOrder( obj, path->getLastNode()->getPosition(), path->getLastNode()->getLayer() );
		else if ( m_airClaim )
		{
			// (E266 12-16, AIR_GOAL_SPREAD; R52TA-12) the air goal's claim stays where the pick made it (6B1B40 at 85's enter)
		}
		else if ( claimsAlways() )
		{
		}
		else
			TheAI->pathfinder()->removeGoal( obj );
		return STATE_SUCCESS;
	}
	Bool m_adjust;		///< the destination was adjusted (and claimed)
	Bool m_airClaim;	///< (E266 12-16, AIR_GOAL_SPREAD) the air goal's claim was made as it entered (ra3AirGoalPick)
};
RA3CreatePathState::~RA3CreatePathState() { }

/// (8136B0 / 813800: the bits 0x80000 / 0x100000 of the object's +132) the object may not move: Red Alert 3's statuses
/// IMMOBILE (51) and IMMOBILE_ALLOW_ROTATE (52) (as AIInternalMoveToState's ra3MoveBlocked), or the engine's IMMOBILE
Bool ra3Immobile( const Object *obj )
{
	if ( obj->testStatus( OBJECT_STATUS_IMMOBILE ) )
		return TRUE;
	static const Int immobile = RA3WeaponStatuses::statusIndex( "IMMOBILE" );
	static const Int allowRotate = RA3WeaponStatuses::statusIndex( "IMMOBILE_ALLOW_ROTATE" );
	return ( immobile >= 0 && RA3WeaponStatuses::isOn( obj, immobile ) )
		|| ( allowRotate >= 0 && RA3WeaponStatuses::isOn( obj, allowRotate ) );
}

/// 86 UnitAIMoveOnPathState in 803CB0 (enter 8136B0, update 813800, cleanup 802FD0; round 18 fsm_child.c 4149-4207,
/// 4568-4690, 4690-4760, E1; its conditions 7FDA00 and 7FDEB0(201), both to 83). The move is the AI's (its virtual +604
/// each frame: AIUpdateInterface::setLocomotorGoalPositionOnPath; the locomotor runs in the AI's update); the state
/// watches it:
/// - enter (8136B0): failure while the object may not move (ra3Immobile); the locomotor's start (6FAA30: Loc64 0x2000
///   and +192 cleared; Generals' Locomotor::startMove), the AI's move started (76D470: friend_startingMove), the moving
///   look (model condition 143, MOVING) when further than 5 from the goal and already faster than a quarter of its top
///   speed (78D170), else off (802EE0); the speed (6D9290: the machine's virtual +64 into AI+76; Generals' FAST_AS_POSSIBLE
///   or, in a formation or a team's waypoint path, the group's), the move sound (80D950), then the arrival check (7F6940): it moves on the frame 86 is entered;
/// - update (813800): with no path, or while it may not move, only goes on (0; with no path 7FDA00 takes it back to 83);
///   else the move, the moving look (off when close enough, stopped (6FB3D0: may not move or blocked frames, AI+400) or
///   with no top speed (777A40)) and 7F6940. It never asks for a path itself: no repath when blocked or when the goal
///   object moved (Generals' AIMoveToState did; the original goes back to 83 by its conditions only);
/// - 7F6940: there when less than the locomotor's close-enough distance is left, or when the path goes on (AI392) further
///   than its speed (Loc+56) and less than two frames are left; a ground mover also within 80 of the path's end
///   (AI virtual +628 taken as isDoingGroundMovement, Generals' place of that check); then the locomotor's goal goes
///   (6FBFD0 -> AI virtual +624: setLocomotorGoalNone; 6FBFD0 not exported: taken as "the path's end is the move's",
///   AI392 0, as Generals' moves (only when the destination is adjusted: at the last point));
/// - cleanup (802FD0): the moving look off, the path dropped and the move ended (70D440 with no path, 6D9320), the
///   speed cap let go (Loc36 = -1: RA3Push::onMoveStateExit). Nothing brakes after that: with no goal (AI+548 0) 7DCFD0
///   goes to 7D8120, which sets the speed (Loc+56) to 0 at once for all but wings (E1; E3: r32 t20p1, unit 985, each of six
///   times 3.3 a frame, 0.0 in the frame it asks for its path again). What brakes at a path's end is 777DC0, before 86
///   ends, by the way left. CSE_RA3_MOVE86_DROP_OLD=1: a ground unit's path kept, it went on along it till the new one came
/// 78D170 and 777A40 go by the speed cap (Loc36) too (getCurLocomotorSpeed). MOVE86_STEPS (8136B0, 6FB3D0, 80D950, E1): the way
/// left is asked before the goal is the path (none yet: 0, so one that begins does not look moving in that frame), PAUSING (53)
/// is stopped too, the sound of the loop comes before the one of the start, and that one is stopped when the next begins or the
/// move is over (the state's +32). CSE_RA3_MOVE86_STEPS_OLD=1: not.
/// Not here: 75D650 (8136B0: one IN_COVER, status 113, leaves it; nothing of the data takes cover); 802FD0's exceptions
/// (with status 157, or 78, its moving look stays on: ours goes), its model conditions 157-159 (BACKING_UP ...), Loc+164 (reverse:
/// not ours)
class RA3MoveToGoalOnPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoveToGoalOnPathState, "RA3MoveToGoalOnPathState" )
public:
	RA3MoveToGoalOnPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_startSound( AHSV_NoSound ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr || ra3Immobile( obj ) )
			return STATE_FAILURE;
		RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor();
		if ( loco )
			loco->startMove();
		RA3Mover::ra3StartMove( obj );	// (E181 12-07, the aircraft move package: 6FAA30 also drops a HOVER flier's h0, R48A 5-3)
		ai->friend_startingMove();
		if ( ai->getPath() && !steps112() )
			ai->setLocomotorGoalPositionOnPath();
		const Coord3D *pos = obj->getPosition();
		const Coord3D *goal = getMachineGoalPosition();
		const Real dz = pos->z - goal->z;
		const Real dy = pos->y - goal->y;
		const Real dx = pos->x - goal->x;
		if ( dz * dz + dy * dy + dx * dx > 25.0f )
		{
			const Real left = leftToGo( ai );
			if ( !stopped( obj, ai ) && loco && currentSpeed( obj ) > ai->getCurLocomotorSpeed() * 0.25f
				&& left > loco->getCloseEnoughDist() )
				obj->setModelConditionState( MODELCONDITION_MOVING );
			else
				RA3AIUpdateInterface::fromAI(ai)->ra3ClearMovingModelCondition();
		}
		if ( ai->getPath() && steps112() )
			ai->setLocomotorGoalPositionOnPath();
		ai->setDesiredSpeed( FAST_AS_POSSIBLE );
		const Bool asTeam = ( childOf( this )->getFlags() & SageChildMachine::CHILD_AS_TEAM ) != 0;
		if ( asTeam && RA3GroupOrders::withoutGroups() )
			ai->setDesiredSpeed( RA3GroupOrders::teamSpeedOf( obj ) );
		else if ( ( asTeam || obj->getFormationID() != NO_FORMATION_ID ) && ai->getGroup() )
			ai->setDesiredSpeed( ai->getGroup()->getSpeed() );
		moveSound( obj );
		return arrival();
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr || ra3Immobile( obj ) || ai->getPath() == nullptr )
			return STATE_CONTINUE;
		ai->setLocomotorGoalPositionOnPath();
		const RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor();
		if ( loco == nullptr || leftToGo( ai ) < loco->getCloseEnoughDist() || stopped( obj, ai )
			|| ai->getCurLocomotorSpeed() == 0.0f )
			RA3AIUpdateInterface::fromAI(ai)->ra3ClearMovingModelCondition();
		else
			obj->setModelConditionState( MODELCONDITION_MOVING );
		return arrival();
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		if ( RA3DrawableExtension::moveLoopOn() )		// (802FD0)
			RA3DrawableExtension::stopMoveLoop( obj );
		stopStartSound();
		// (802FD0, E1) with status 157 (its way is made again) or 78 (it runs down whom it fights) it goes on looking as if it moved; BACKING_UP, CLIMBING
		// and RAPPELLING end with the way, and it does not drive backwards any more. CSE_RA3_MOVEEXIT_LOOKS_OLD=1: MOVING off each time, the others not here
		const Bool looks112 = stateOf112( CSE_LOGIC_ENV("CSE_RA3_MOVEEXIT_LOOKS_OLD") );
		static const Int remade = ra3Status( "RESET_GOAL_POSITION" ), runsDown = ra3Status( "RUNNING_DOWN_FROM_BEHIND" );
		const Bool looksMoving = looks112 && ( ( remade >= 0 && RA3WeaponStatuses::isOn( obj, remade ) ) || ( runsDown >= 0 && RA3WeaponStatuses::isOn( obj, runsDown ) ) );
		if ( looksMoving )
			;
		else if ( AIUpdateInterface *aiExit = obj->getAI() )
			RA3AIUpdateInterface::fromAI(aiExit)->ra3ClearMovingModelCondition();
		else
			obj->clearModelConditionState( MODELCONDITION_MOVING );
		AIUpdateInterface *ai = obj->getAI();
		if ( looks112 )
		{
			obj->clearModelConditionState( MODELCONDITION_BACKING_UP );
			obj->clearModelConditionState( MODELCONDITION_CLIMBING );
			obj->clearModelConditionState( MODELCONDITION_RAPPELLING );
			if ( ai && ai->hasCurLocomotor() )
				RA3AIUpdateInterface::fromAI(ai)->setRA3ReverseMove( FALSE );
		}
		// (802FD0, E1) with status 157 the move is not ended (6D9320) either. CSE_RA3_MOVEEXIT_STEPS_OLD=1: it is, as before
		static const Int keepsGoal = ra3Status( "RESET_GOAL_POSITION" );
		if ( ai && !( RA3Push::moveExitSteps() && keepsGoal >= 0 && RA3WeaponStatuses::isOn( obj, keepsGoal ) ) )
			ai->friend_endingMove();
		// (F10 third, r25 B D-4, E1: 802FD0) on the native aircraft path an airborne unit's move ends as the original's:
		// the locomotor's goal and the path go (without status 157 RESET_GOAL_POSITION). CSE_RA3_MOVE86_EXIT_OLD=1: kept, as
		// before. Any other's too (70D440, then 6D9320: it does not ask what moves it): CSE_RA3_MOVE86_DROP_OLD=1: kept
		static const Int resetGoal = ra3Status( "RESET_GOAL_POSITION" );
		const char *exitOld = CSE_LOGIC_ENV("CSE_RA3_MOVE86_EXIT_OLD");
		const Bool flies = ai != nullptr && !ai->isDoingGroundMovement();
		const Bool drops = ai != nullptr && ( ( flies && nativeAircraftMove( obj ) ) ||
			( RA3AIUpdateInterface::ra3Move86DropsOn() && !( flies && exitOld != nullptr && exitOld[0] == '1' ) ) );
		if ( drops && !( resetGoal >= 0 && RA3WeaponStatuses::isOn( obj, resetGoal ) ) )
		{
			ai->setLocomotorGoalNone();
			ai->destroyPath();
			RA3AIUpdateInterface::fromAI(ai)->ra3MoveEndDropped();
		}
		// (802FD0's end, E1: AI+380 0, with status 157 too) when its last straight path was made is forgotten: 7A96B0, the way away from
		// another, reads it alone, and does not wait two seconds then. CSE_RA3_MOVE86_DROP_OLD=1: it stays
		if ( ai && RA3AIUpdateInterface::ra3Move86DropsOn() )
			ai->friend_forgetPathTime();
		// (rules 4, R40D-6; r25 B, E1: 802FD0 drops the path only without status 157) with 157 the path stays past the move's
		// end (AIUpdateInterface::update keeps it)
		if ( ai && resetGoal >= 0 && RA3WeaponStatuses::isOn( obj, resetGoal ) )
			RA3AIUpdateInterface::fromAI(ai)->ra3SetMoveEndKeep( TRUE );
		RA3Push::onMoveStateExit( obj );
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		// 2: (F2 part 2) no Generals move inside (1: read past it)
		XferVersion currentVersion = 2;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		if ( version < 2 )
		{
			SageAIMoveOutOfTheWayState *old = newInstance(SageAIMoveOutOfTheWayState)( rootMachineOf( getMachine() ) );
			xfer->xferSnapshot( old );
			deleteInstance( old );
		}
	}
	virtual void loadPostProcess() override { }
private:
	/// 70D500: the way left on the path (Generals' getLocomotorDistanceToGoal); 200 with no path
	static Real leftToGo( AIUpdateInterface *ai )
	{
		return ai->getPath() ? ai->getLocomotorDistanceToGoal() : 200.0f;
	}
	/// Loc+56: the speed it goes now (per frame); (F10 third, r25 B D-4) never below 0 in the original: on the native
	/// aircraft path the speed's size (CSE_RA3_MOVE86_EXIT_OLD=1: the forward speed, as before)
	static Real currentSpeed( const Object *obj )
	{
		if ( RA3Mover::keepsSpeed() )
			if ( const RA3AIUpdateInterface *its = RA3AIUpdateInterface::of( obj ) )
				if ( its->getRA3Mover() != nullptr && its->getRA3CurLocomotor() != nullptr )
					return its->getRA3Mover()->getLoco().speed;
		if ( obj->getPhysics() == nullptr )
		{
			if ( RA3Locomotor::ra3NoPhysicsMoverOn() && obj->getAI() != nullptr && RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3Mover() != nullptr )
				return RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3Mover()->getLoco().speed;
			return 0.0f;
		}
		if ( obj->getAI() != nullptr && RA3Mover::droneHoverMoverOn( obj, RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3CurLocomotor() ) && RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3Mover() != nullptr )
			return RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3Mover()->getLoco().speed;
		if ( nativeAircraftMove( obj ) )
			return obj->getPhysics()->getVelocityMagnitude();
		return obj->getPhysics()->getForwardSpeed2D();
	}
	/// (F10 third, r25 B D-4) the object's machine is Red Alert 3's native aircraft one (mode 1 / 2 / 4 / 13 / 14 / 15,
	/// aircraftNative) and CSE_RA3_MOVE86_EXIT_OLD is not set
	static Bool nativeAircraftMove( const Object *obj )
	{
		const Bool old = CSE_LOGIC_ENV("CSE_RA3_MOVE86_EXIT_OLD") && CSE_LOGIC_ENV("CSE_RA3_MOVE86_EXIT_OLD")[0] == '1';
		if ( old || obj->getAI() == nullptr )
			return false;
		if ( RA3Mover::droneHoverMoverOn( obj, RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3CurLocomotor() ) )
			return true;
		const SageMachine *m = dynamic_cast<const SageMachine *>( const_cast<Object *>( obj )->getAI()->getRootStateMachine() );
		return m != nullptr && aircraftNative( m->getMode() );
	}
	static Bool steps112() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_MOVE86_STEPS_OLD") ); }
	/// 6FB3D0: PAUSING (53), it may not move, or it was blocked (AI+400: the blocked frames)
	static Bool stopped( const Object *obj, const AIUpdateInterface *ai )
	{
		static const Int pausing = ra3Status( "PAUSING" );
		return ra3Immobile( obj ) || ai->getNumFramesBlocked() > 0 || ( pausing >= 0 && RA3WeaponStatuses::isOn( obj, pausing ) && steps112() );
	}
	/// (8136B0, 802FD0, 80D950: the state's +32) the start's sound ends with the move
	void stopStartSound()
	{
		if ( m_startSound >= AHSV_FirstHandle )
			TheAudio->removeAudioEvent( m_startSound );
		m_startSound = AHSV_NoSound;
	}
	/// 80D950: 7FD8F0, the loop; then the move's start sound, the one of a damaged one when it has it
	void moveSound( const Object *obj )
	{
		const Bool steps = steps112();
		if ( steps && RA3DrawableExtension::moveLoopOn() )
			RA3DrawableExtension::startMoveLoop( obj );
		const BodyModuleInterface *body = obj->getBodyModule();
		const AudioEventRTS *start = nullptr;
		if ( body && IS_CONDITION_WORSE( body->getDamageState(), BODY_DAMAGED ) )
			start = RA3SoundSelectorClientUpdate::find( obj, "SoundMoveStartDamaged" );
		if ( start == nullptr )
			start = RA3SoundSelectorClientUpdate::find( obj, "SoundMoveStart" );
		if ( start )
		{
			AudioEventRTS sound( *start );
			sound.setObjectID( obj->getID() );
			stopStartSound();
			const AudioHandle playing = TheAudio->addAudioEvent( &sound );
			if ( steps )
				m_startSound = playing;
		}
		if ( !steps && RA3DrawableExtension::moveLoopOn() )
			RA3DrawableExtension::startMoveLoop( obj );
	}
	AudioHandle m_startSound;		///< (+32) not saved: a sound of before is over
	/// 7F6940
	StateReturnType arrival()
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		const RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor();
		if ( loco == nullptr )
			return STATE_CONTINUE;
		// CustomSageEngine (P0-5 path cap, rules 4): not there on a partial path (its extend is asked for: AIUpdateInterface::
		// ra3MaybeExtendPath). (e19_exp; IDA round 31 B 31.1.9: the original's arrivals look not at completeness, 7F8FF0 as
		// 7F6940; the coordinator 11-14) there too, its extend dropped below: by default in a rules-4 game since the four
		// route switches turned (the four-switch package B; RA3Pathfinder::ra3FourDefaultOld); CSE_RA3_PARTIAL_ARRIVE_OLD=1: not
		// there, as before (AIInternalMoveToState::update)
		const Bool partialArriveOld = RA3Pathfinder::ra3FourDefaultOld( CSE_LOGIC_ENV( "CSE_RA3_PARTIAL_ARRIVE_OLD" ) );
		if ( RA3AIUpdateInterface::fromAI(ai)->ra3PathPartial() && partialArriveOld )
			return STATE_CONTINUE;
		const Real left = leftToGo( ai );
		// (diagnosis, reads only) CSE_RA3_MOVE86_LOG=<object ID>: 7F6940's numbers each frame
		static const UnsignedInt s_m86Log = getenv( "CSE_RA3_MOVE86_LOG" ) ? (UnsignedInt)atoi( getenv( "CSE_RA3_MOVE86_LOG" ) ) : 0u;
		if ( s_m86Log != 0u && (UnsignedInt)obj->getID() == s_m86Log )
		{
			const Coord3D *g = getMachineGoalPosition();
			const Coord3D *e = ai->getPath() && ai->getPath()->getLastNode() ? ai->getPath()->getLastNode()->getPosition() : g;
			fprintf( stderr, "[m86] f%u at %.0f %.0f left %.1f close %.1f speed %.1f extra %.1f goal %.0f %.0f end %.0f %.0f ground %d\n",
				TheGameLogic->getFrame(), obj->getPosition()->x, obj->getPosition()->y, left, loco->getCloseEnoughDist(),
				currentSpeed( obj ), ai->getPathExtraDistance(), g->x, g->y, e->x, e->y, (int)ai->isDoingGroundMovement() );
		}
		// CustomSageEngine (rules 4, S-F SM-09; diagnosis, reads only) CSE_RA3_ARRIVE_EXTRA_LOG=1: AI392 (AI+0x188) not 0 at this test
		// (DEFERRED 173: the original's t33c-new, always 0, E3): the frame, the unit, the value and the root machine's path
		static const Bool s_arrExtraLog = getenv( "CSE_RA3_ARRIVE_EXTRA_LOG" ) && getenv( "CSE_RA3_ARRIVE_EXTRA_LOG" )[0] == '1';
		if ( s_arrExtraLog && ai->getPathExtraDistance() != 0.0f )
		{
			char path[96] = "?";
			if ( const SageMachine *m = dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) )
				m->describePath( path, (Int)sizeof(path) );
			fprintf( stderr, "[arrextra] f%u %u %s extra %.1f left %.1f path %s\n", TheGameLogic->getFrame(),
				(unsigned)obj->getID(), obj->getTemplate()->getName().str(), ai->getPathExtraDistance(), left, path );
		}
		if ( loco->getCloseEnoughDist() <= left )
		{
			const Real speed = currentSpeed( obj );
			if ( ai->getPathExtraDistance() <= speed || speed + speed <= left )
				return STATE_CONTINUE;
		}
		Path *path = ai->getPath();
		if ( path && ai->isDoingGroundMovement() )
		{
			const Coord3D *end = path->getLastNode() ? path->getLastNode()->getPosition() : getMachineGoalPosition();
			const Real dy = obj->getPosition()->y - end->y;
			const Real dx = obj->getPosition()->x - end->x;
			if ( dy * dy + dx * dx > 6400.0f )
				return STATE_CONTINUE;
		}
		// (e19_exp) there on a partial path: its extend goes
		if ( RA3AIUpdateInterface::fromAI(ai)->ra3PathPartial() )
			RA3AIUpdateInterface::fromAI(ai)->ra3DropExtend();
		// (F10 third, r25 B D-4, E1: 6FBFD0) on the native aircraft path: not PARACHUTING, not 93 IS_LEAVING_FACTORY (AI
		// vt+508 = 7A8B70, always true, overridden by none of the ten AI vtables: round 26 D 26.4.2; the child's +124: not
		// known, taken as yes) -> the locomotor's goal goes, whatever the way on (AI392)
		// (rules 4, the dock package W2) the +124 cleared (a dock move to bone 1 / 2): 6FBFD0 false, no vt+624: the locomotor
		// keeps its goal, the bone's point (7F6940, r20 f2rest.c; 6FBFD0 r24 pe24.c, E1)
		const Bool keepGoal = noAdjust( this );
		if ( nativeAircraftMove( obj ) )
		{
			static const Int leaving = ra3Status( "IS_LEAVING_FACTORY" );
			if ( !keepGoal && !obj->testStatus( OBJECT_STATUS_PARACHUTING ) && !( leaving >= 0 && RA3WeaponStatuses::isOn( obj, leaving ) ) )
				ai->setLocomotorGoalNone();
			return STATE_SUCCESS;
		}
		// (7F6940, 6FBFD0, E1: nor while it leaves its factory or hangs on a parachute; the way on is always 0 here in 1.12, E3)
		// CSE_RA3_ARRIVE_LEAVING_OLD=1: then too
		if ( !keepGoal && ai->getPathExtraDistance() == 0.0f && !( stateOf112( CSE_LOGIC_ENV("CSE_RA3_ARRIVE_LEAVING_OLD") ) && pickBarred( this ) ) )
			ai->setLocomotorGoalNone();
		return STATE_SUCCESS;
	}
};
RA3MoveToGoalOnPathState::~RA3MoveToGoalOnPathState() { }

/// 87 UnitAIRotateToAngleState (enter 7F73E0, update 7EF130, cleanup 7EF140). F2 part 3 (IDA round 19 19.6.6.1 /
/// 19.6.6.2, fsm19.c 1376-1389 and 1443-1465, E1): the enter succeeds at once when the machine has no angle (+84
/// FLT_MAX), else it is a step of the turn (7EF080, rotateStep); the update the step: within pi/20 the facing is set to
/// the angle, success. The angle is the root's, copied at 1's enter (609A70); 601890 writes the root's (orders with a
/// facing: AIUpdateInterface_order37*, 17 callers; round 20). The cleanup: the AI's angle (+500) FLT_MAX, its locomotor
/// goal none only while it is still an angle (+548 == 3: setLocomotorGoalNone). Ours: the root's angle is the order's
/// facing (MSG_RA3_MOVE_FACING: AIUpdateInterface::setRA3FinalFacing), written just after the move began, so after
/// 1's enter: taken here when the machine has none (1's cleanup takes it off the AI). +500 not written: our
/// m_locomotorGoalData is also an explicit position's, and unused with the goal none. CSE_RA3_ROTATE_ANGLE_OLD=1:
/// success at once, the AI turns to the facing once idle (S3-3), as before. Gap: a move that ends in its own enter (104
/// skips it) is over before the order writes its facing: the AI's turn once idle does it
class RA3RotateToAngleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RotateToAngleState, "RA3RotateToAngleState" )
public:
	RA3RotateToAngleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( rotateAngleOld() )
			return STATE_SUCCESS;
		SageChildMachine *machine = childOf( this );
		Real facing;
		const AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( machine->getAngle() == FLT_MAX && ai && RA3AIUpdateInterface::fromAI(ai)->getRA3FinalFacing( &facing ) )
			machine->setAngle( facing );
		if ( machine->getAngle() == FLT_MAX )
			return STATE_SUCCESS;
		return rotateStep( this );
	}
	virtual StateReturnType update() override { return rotateAngleOld() ? STATE_SUCCESS : rotateStep( this ); }
	virtual void onExit( StateExitType status ) override
	{
		if ( rotateAngleOld() )
			return;
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai && ai->isLocomotorGoalAngle() )
			ai->setLocomotorGoalNone();
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3RotateToAngleState::~RA3RotateToAngleState() { }

State *makeMoveToGoal( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitMoveToGoalState)( machine, def ); }
State *makeAttemptSkipMove( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3AttemptSkipMoveState)( machine, def ); }
State *makeCreatePath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3CreatePathState)( machine, def ); }
State *makeMoveToGoalOnPath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3MoveToGoalOnPathState)( machine, def ); }
/// 803120's 86 is 803CB0's class (E1: both machines give it the vtable C55360: 8136B0 / 813800 / 802FD0). CSE_RA3_GIVEWAY86_OLD=1: Zero
/// Hour's AIMoveOutOfTheWayState inside, on the root machine, as before
static Bool giveWay86On() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_GIVEWAY86_OLD") ); }
State *makeMoveOnPath( StateMachine *machine, const SageFsm::StateDef &def )
{
	return giveWay86On() ? makeMoveToGoalOnPath( machine, def ) : newInstance(RA3MoveOnPathOldState)( machine, def );
}
State *makeRotateToAngle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3RotateToAngleState)( machine, def ); }

/// 7FDEB0 with the argument 201 (803CB0's 37 and 86, to 83: the path made again): the object's status 201, which 76F200
/// sets when it finds no way round (its result 2; round 17 fresh check, E1 fsm_frame.c 3997-4119); the condition tests
/// it and takes it off (round 19 19.6.6.3: not in a function, its machine code fsm19.c 6608-6619 / fsm19.asm 8352 on,
/// E2). Ours: RA3PushState::rebuildPath (RA3Push's
/// repath, rules 4 physics), taken here (it lasts to the end of this machine update anyway)
Bool noWayRound( State *state, Int arg )
{
	AIUpdateInterface *ai = state->getMachineOwner() ? state->getMachineOwner()->getAI() : nullptr;
	return ai != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3TakePathRebuild();
}

/// 803CB0's conditions of 37 and 86, in the original's order (C580EC: 7FDA00 -> 83, 7FDEB0(201) -> 83)
const SageFsm::CondDef MOVE_TO_GOAL_CONDS[] =
{
	{ &noPath,     83, 0,   "no path" },
	{ &noWayRound, 83, 201, "no way round (status 201)" },
};

/// 803CB0 MoveToGoalStateMachine (state_defs.tsv b1, the original's order: 104 the default)
const SageFsm::StateDef MOVE_TO_GOAL_ROWS[] =
{
	{ 104, "UnitAIAttemptSkipMoveState", &makeAttemptSkipMove,  0, 87, 83, nullptr, 0, nullptr, 0 },
	{ 83,  "UnitAIStartMoveState",       &makeStartMove,        0, 85, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 85,  "UnitAICreatePathState",      &makeCreatePath,       0, 37, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 37,  "UnitAIRotateToPathState",    &makeRotateToPath,     0, 86, 86, MOVE_TO_GOAL_CONDS, 2, nullptr, 0 },
	{ 86,  "UnitAIMoveOnPathState",      &makeMoveToGoalOnPath, 0, 87, EXIT_MACHINE_WITH_FAILURE, MOVE_TO_GOAL_CONDS, 2, nullptr, 0 },
	{ 87,  "UnitAIRotateToAngleState",   &makeRotateToAngle,    0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef MOVE_TO_GOAL_MACHINE =
{
	"MoveToGoalStateMachine", 0x803CB0, MOVE_TO_GOAL_ROWS,
	(UnsignedShort)( sizeof(MOVE_TO_GOAL_ROWS) / sizeof(MOVE_TO_GOAL_ROWS[0]) )
};

//-------------------------------------------------------------------------------------------------
// (rules 4, F3-0) the attack machines' conditions (IDA round 20 C 20.5.2: atk20.c, E1; 81C5E0 and 7F22B0, 8233C0's 92:
// round 11 b1 state_defs.tsv, E2, their code not exported), in the original's order for each row: 81FCC0
// AttackObjectStateMachine (91 C5A720, 1 C5A6D0, 8 C5A6AC), 8203C0 ForceAttackObjectStateMachine (91 C5A898, 1 C5A858),
// 8233C0 AttackPositionStateMachine (92 C5A7D8). (F3-1) Their target is the child machine's goal object (6112F0:
// SageChildMachine::goalObject); the weapon tests are Generals' (the current weapon's range and status) where the
// original asks its weapon set (Slot_match52, 8044E0, 6DD370, 6FED50: not exported), each named below
//-------------------------------------------------------------------------------------------------

/// 6112F0 on the machine a state is in: its goal object (goal type 1: the object; 0: the owner's current target)
/// (S-D) a root's own state (mode 5's 10 / 11 / 9 since S-D: its machine the SageMachine, not a child): the root
/// machine's goal object (the original's states read their machine's, 6112F0, the root's too)
Object *goalOf( State *state )
{
	SageChildMachine *child = dynamic_cast<SageChildMachine *>( state->getMachine() );
	return child != nullptr ? child->goalObject() : state->getMachineGoalObject();
}

/// the weapon template's +314 byte (IDA round 21 A items 4 / 10, E1: 6FED50's "busy" needs it set, 81C350's firing on
/// the move needs it clear). F3-2: +314 is FinishAttackOnceStarted (IDA round 22 A 22.1.8, E1: 496930 stores that bool
/// there; its only readers are 6FED50 and 81C350), which our importer gives (RA3FinishAttackOnceStarted, IDA round 14
/// 14.2.1); clear with CSE_RA3_WEAPON14_OLD=1, as everywhere. CSE_RA3_ATTACK_FINISHONCE_OLD=1: clear for every
/// weapon (as F3-1)
Bool weaponTemplate314( const Weapon *weapon )
{
	if ( weapon == nullptr || attackFinishOnceOld() )
		return false;
	return RA3WeaponTemplate::of(weapon->getTemplate()).isRA3FinishAttackOnceStarted() && RA3WeaponTemplate::ra3Round14On();
}

/// 6FED50 (IDA round 21 A item 4, E1): the weapon template's +314 set and the weapon's own state machine in PreFire (1)
/// or Fire (2), or in Ready (0) with its fire request (+96) (IDA round 22 A 22.1.8 item 3, E1: so too with no weapon
/// state machine; one with no current state is not busy). Ours (F3-2): Weapon::ra3Finishing, IDA round 14's port of
/// this same 6FED50 (aiming its shot, aimed and not fired yet, or in Fire for its FiringDuration); F3-1's PRE_ATTACK /
/// BETWEEN_FIRING_SHOTS also counted the time between shots, which 6FED50 does not. CSE_RA3_ATTACK_FINISHONCE_OLD=1:
/// never busy (F3-1: +314 clear)
/// 6FB720 with -1 (6F7C60, else 6F7C10; E1): the weapon in use of its first slot, by their numbers. 81C350, 81C520, 7F25B0, 81C560, 7FDD10, 7F5090, 82B930,
/// 7F6760, 6A01A0 and 6A3DB0 (the view), and 8044E0 of a rider, ask with it (E2: its callers). CSE_RA3_FIRST_IN_USE_OLD=1: the weapon in hand, whichever slot's
static const Weapon *firstInUse( const Object *obj )
{
	const Weapon *inHand = obj != nullptr ? obj->getCurrentWeapon() : nullptr;
	if ( inHand == nullptr || !stateOf112( CSE_LOGIC_ENV("CSE_RA3_FIRST_IN_USE_OLD") ) )
		return inHand;
	const RA3WeaponSet &set = RA3WeaponSet::of( obj );
	Int first = 0;
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const Int id = obj->getWeaponInWeaponSlot( (WeaponSlotType)i ) != nullptr ? set.getRA3SlotIdOf( (WeaponSlotType)i ) : 0;
		if ( id > 0 && ( first == 0 || id < first ) )
			first = id;
	}
	if ( first == 0 || set.getRA3SlotIdOf( inHand->getWeaponSlot() ) == first )
		return inHand;
	const AIUpdateInterface *ai = obj->getAI();
	const Weapon *its = set.ra3WeaponInUseOf( first, obj, ai != nullptr ? ai->getCurrentVictim() : nullptr );
	return its != nullptr ? its : inHand;
}
Bool weaponBusy( const Object *obj )
{
	const Weapon *weapon = firstInUse( obj );
	if ( weapon == nullptr || !weaponTemplate314( weapon ) )
		return false;
	return RA3Weapon::orNone(weapon).ra3Finishing();
}

/// 725950 for an object (f3d; IDA round 23 B 23.3.3, fa23.c E1) with its last argument 1 (747220, and 7421B0 from
/// Slot_match52: the minimum range asked) and its a6 0, from `from` (the owner's place, or a cell's for 804620):
/// - a MeleeWeapon (+303): the owner's layer (+1108) 1 and the target's 18 or above -> no (no layer of ours is 18 or
///   above: left out); the layers differ and the two heights more than 10 apart -> no (ours: Object::getLayer);
/// - the distance squared: with UseCenterForRangeCheck (+325) the centres' in 2D, the owner's own place (a2+56 / +60, not
///   `from`: as the original); else between the two geometries from `from` (9860B0 / 7189B0 / 68A3E0: ours the
///   partition's 2D distance between the bounding circles, as Weapon::isWithinAttackRange, getGoalDistanceSquared from
///   another place);
/// - too near when the minimum range (MinimumAttackRange less 5, at least 0: getRA3MinimumAttackRange; 0 with the
///   owner's +132 0x80: not ours) squared less 1 is above it; out of reach when 713770's reach (Weapon::getRA3Reach, the
///   target's height less `from`'s) squared is below it;
/// - a ContactWeapon (+324) against a target whose template has +192 0x200 (KindOf 9, STRUCTURE): only when the two
///   geometries touch at their places (9881D0 with the owner's angle 0 and the target's +68: ours
///   PartitionManager::geomCollidesWithGeom).
/// A bridge as anything else. CSE_RA3_BRIDGE_IN_RANGE_OLD=1: Weapon's (its two attack points). CSE_RA3_RANGE_OBJ_OLD=1: Weapon::isWithinAttackRange from the owner's
/// place, isGoalPosWithinAttackRange from another (F3-3 / F3-3b)
Bool objectInRange( const Weapon *weapon, const Object *obj, const Coord3D *from, const Object *target, Bool nearToo = TRUE, const Coord3D *asIfAt = nullptr )
{
	const Bool here = from == obj->getPosition();
	if ( rangeObjOld() || ( target->isKindOf( KINDOF_BRIDGE ) && !stateOf112( CSE_LOGIC_ENV("CSE_RA3_BRIDGE_IN_RANGE_OLD") ) ) )
		return here ? weapon->isWithinAttackRange( obj, target )
			: weapon->isGoalPosWithinAttackRange( obj, from, target, target->getPosition() );
	if ( RA3Weapon::ra3ReachOn() )	// (WEAPON_REACH: the weapon's own rule, so that both always say the same)
		return RA3Weapon::orNone(weapon).ra3ReachesFrom( obj, *from, target, nullptr, nearToo, asIfAt );
	const WeaponTemplate *tmpl = weapon->getTemplate();
	const Coord3D *at = target->getPosition();
	if ( RA3WeaponTemplate::of(tmpl).isRA3MeleeWeapon() && obj->getLayer() != target->getLayer() && fabs( from->z - at->z ) > 10.0f )
		return false;
	Real distSqr;
	if ( RA3WeaponTemplate::of(tmpl).isRA3UseCenterForRangeCheck() )
	{
		const Coord3D *own = obj->getPosition();
		const Real dx = at->x - own->x, dy = at->y - own->y;
		distSqr = dx * dx + dy * dy;
	}
	else
		distSqr = here ? ThePartitionManager->getDistanceSquared( obj, target, FROM_BOUNDINGSPHERE_2D )
			: ThePartitionManager->getGoalDistanceSquared( obj, from, target, FROM_BOUNDINGSPHERE_2D );
	const Real least = RA3WeaponTemplate::of(tmpl).getRA3MinimumAttackRange();
	if ( least * least - 1.0f > distSqr )
		return false;
	const Real reach = RA3Weapon::orNone(weapon).getRA3Reach( obj, at->z - from->z );
	if ( reach * reach < distSqr )
		return false;
	if ( !RA3WeaponTemplate::of(tmpl).isRA3ContactWeapon() || !target->isKindOf( KINDOF_STRUCTURE ) )
		return true;
	return ThePartitionManager->geomCollidesWithGeom( from, obj->getGeometryInfo(), 0.0f, at, target->getGeometryInfo(),
		target->getOrientation() );
}

/// 6FEA10 (IDA round 21 A items 7 / 9, mtao21.c E1): the target nearer than the weapon template's +8 less 5, that above
/// 0. F3-2: +8 is MinimumAttackRange (IDA round 22 A 22.1.8, E1; its CPU cases C22.1a-c E2), so it says "too near to
/// shoot", not "in range" (round 21 A's reading); +8 less 5, at least 0, is 6DED20, our
/// WeaponTemplate::getRA3MinimumAttackRange (R11.2, IDA round 6). The distance 68A450 (22.1.8 item 1, E1): the 2D one
/// between the edges (the centres' less both radii, Object+288: our bounding circles; at least 0), squared.
/// CSE_RA3_ATTACK_MINRANGE_OLD=1: the AttackRange less 5 and the centres' distance (3D), as F3-1
Bool insideMinimumRange( const Weapon *weapon, const Object *obj, const Object *target )
{
	if ( weapon == nullptr || target == nullptr )
		return false;
	const WeaponTemplate *tmpl = weapon->getTemplate();
	const Real range = attackMinRangeOld() ? tmpl->getUnmodifiedAttackRange() - 5.0f : RA3WeaponTemplate::of(tmpl).getRA3MinimumAttackRange();
	if ( range <= 0.0f )
		return false;
	const Coord3D *a = obj->getPosition();
	const Coord3D *b = target->getPosition();
	if ( attackMinRangeOld() )
	{
		const Real dx = b->x - a->x, dy = b->y - a->y, dz = b->z - a->z;
		return range * range > dx * dx + dy * dy + dz * dz;
	}
	const Real dx = b->x - a->x, dy = b->y - a->y;
	Real d = sqrtf( dx * dx + dy * dy ) - obj->getGeometryInfo().getBoundingCircleRadius()
		- target->getGeometryInfo().getBoundingCircleRadius();
	if ( d < 0.0f )
		d = 0.0f;
	return range * range > d * d;
}

/// 80DB80 (IDA round 21 A items 7 / 10, fire21.c E1): the target runs away from the owner: (with an AI target record,
/// its template's +32 flag set: not ours) the target has a locomotor (AI+540); its facing (turned round when its
/// locomotor moves backwards, +64 0x80) and the unit line from the owner to it give a dot of 0.25 or more; and it moves
/// at more than a quarter of its top speed (78D170: its locomotor's +56 against 75C8C0 with the Loc36 ceiling). Ours:
/// its Red Alert 3 mover's step (RA3MoverLoco) and its locomotor's top speed (getMaxSpeedForCondition)
Bool targetRunsAway( const Object *obj, const Object *target )
{
	const AIUpdateInterface *ownerAi = obj ? obj->getAI() : nullptr;
	if ( ownerAi != nullptr && !rauAiFsmOld() && !RA3AIUpdateInterface::fromAI(ownerAi)->ra3CanChaseAttack() )
		return false;
	const AIUpdateInterface *ai = target ? target->getAI() : nullptr;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
	const RA3Locomotor *loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
	const RA3Mover *mover = ra3Ai ? ra3Ai->getRA3Mover() : nullptr;
	if ( loco == nullptr || mover == nullptr )
		return false;
	const Coord3D *from = obj->getPosition();
	const Coord3D *to = target->getPosition();
	Real dx = to->x - from->x, dy = to->y - from->y;
	const Real dz = to->z - from->z;
	const Real lengthSqr = dx * dx + dy * dy + dz * dz;
	if ( lengthSqr < 0.0001f )
		return false;
	const Real length = sqrtf( lengthSqr );
	dx /= length;
	dy /= length;
	const Coord3D *facing = target->getUnitDirectionVector2D();
	Real fx = facing->x, fy = facing->y;
	if ( mover->getLoco().flags & RA3_LOCO_BACKWARDS )
	{
		fx = -fx;
		fy = -fy;
	}
	if ( fx * dx + fy * dy < 0.25f )
		return false;
	const char *stopOld = CSE_LOGIC_ENV( "CSE_RA3_LOCO_STOP_SPEED_ZERO_OLD" );
	if ( TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(stopOld != nullptr && stopOld[0] == '1') &&
		!ai->isMoving() )
		return false;
	const BodyModuleInterface *body = target->getBodyModule();
	// (78D170, E1: no more than the cap it goes at) CSE_RA3_CHASE_TOP_CAP_OLD=1: its own top speed
	const Real top = stateOf112( CSE_LOGIC_ENV("CSE_RA3_CHASE_TOP_CAP_OLD") ) ? RA3Push::arrivalSpeed( target )
		: loco->getMaxSpeedForCondition( body ? body->getDamageState() : BODY_PRISTINE );
	return mover->getLoco().speed > top * 0.25f;
}

/// 7F2610 (atk20.c, E1): the goal object's relationship to the owner (Id_compare220) is not the one the machine was made
/// with (+128, from 10's +40)
Bool attackRelationshipChanged( State *state, Int arg )
{
	const Object *target = goalOf( state );
	return target != nullptr && (Int)state->getMachineOwner()->getRelationship( target ) != childOf( state )->getRelationship();
}

static Bool victimZonesOn() { return RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_VICTIM_ZONE_OLD") ); }

/// (6E24C0, 6E6BE0, E1 + E2) a tree, a fence, a crate: a PropBody has no dome's number but one of its own, so it is always in another zone than
/// whoever aims at it, but for a PropBody. CSE_RA3_PROP_DOME_OLD=1: as any other
static Bool propOutOfReach( const Object *obj, const Object *victim )
{
	const auto isProp = []( const Object *one ) { return dynamic_cast<const RA3PropBody *>( one->getBodyModule() ) != nullptr; };
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_PROP_DOME_OLD") ) && isProp( victim ) && !isProp( obj );
}

/// 7FDA30 (E1 + E2): out of the owner's reach, for it is inside something (but for the one he was told to attach to, 6DE1B0), or shut in (status 64 ENCLOSED), or the two are in different domes' zones
static Bool victimShutAway( const Object *obj, const Object *victim )
{
	static const Int enclosed = ra3Status( "ENCLOSED" );
	return ( victim->getContainedBy() != nullptr && !RA3AttachUpdate::ra3ToldToTake( obj, victim ) ) ||
		( enclosed >= 0 && RA3WeaponStatuses::isOn( victim, enclosed ) ) ||
		RA3EncloseUpdate::zoneOf( obj ) != RA3EncloseUpdate::zoneOf( victim ) || propOutOfReach( obj, victim );
}

/// 80DB20 (E1): no goal object, or it is gone: dead (+1137 bit 0: ours effectively dead), destroyed (status 0), 7FDA30
/// (victimShutAway), or the owner's status 78 RUNNING_DOWN_FROM_BEHIND (+136 0x4000)
Bool attackTargetGone( State *state, Int arg )
{
	const Object *target = goalOf( state );
	if ( target == nullptr || target->isEffectivelyDead() || target->isDestroyed() )
		return true;
	if ( !victimZonesOn() )
		return false;
	static const Int runningDown = ra3Status( "RUNNING_DOWN_FROM_BEHIND" );
	const Object *obj = state->getMachineOwner();
	return victimShutAway( obj, target ) || ( runningDown >= 0 && RA3WeaponStatuses::isOn( obj, runningDown ) );
}

/// 7185B0 with its third argument 1 (IDA round 22 A 22.1.2, f3e22.c E1): the target is hidden from the owner's player
/// (6DD460, owner+0x418); not when its +244's +318 bit 0 is set (not known: not ours)
Bool hiddenFromUs( const Object *target, const Object *owner )
{
	return RA3Visibility::hiddenFrom( target, owner->getControllingPlayer() );
}

/// (6FB880, E1) one with the KindOf 275 ATTACH_ATTACK (the Terror Drone) that sits on it does not lose it from sight. CSE_RA3_ATTACH_HIDDEN_OLD=1: it does
static Bool sitsOnIt( const Object *obj, const Object *target )
{
	static const Int attachAttack = RA3GameObjectTemplate::kindOfBit( "ATTACH_ATTACK" );
	const RA3AttachUpdate *its = RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfBit( attachAttack ) ? RA3AttachUpdate::of( obj ) : nullptr;
	return its != nullptr && its->getParentID() == target->getID() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_ATTACH_HIDDEN_OLD") );
}

/// 7F22E0 (E1: 7185B0(target, the owner's player, 1) && !6FB880(target, owner)): the owner may not attack the goal
/// object. F3-3 (IDA round 22 A 22.1.2 / change 6, f3e22.c E1): it is a stealth test, the target hidden from us
/// (hiddenFromUs) and we not attached to it (sitsOnIt); no weapon, anti-mask, relationship or garrison test (a Hammer against an
/// aircraft does not end here). CSE_RA3_ATTACK_STEALTHCOND_OLD=1: Generals' test for an attack going on
/// (ATTACK_CONTINUED_TARGET) says not possible (F3-1)
Bool attackNotAllowed( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	const Object *target = goalOf( state );
	if ( target == nullptr )
		return false;
	if ( !attackStealthCondOld() )
		return hiddenFromUs( target, obj ) && !sitsOnIt( obj, target );
	const AIUpdateInterface *ai = obj->getAI();
	return obj->getAbleToAttackSpecificObject( ATTACK_CONTINUED_TARGET, target, ai ? ai->getLastCommandSource() : CMD_FROM_AI )
		== ATTACKRESULT_NOT_POSSIBLE;
}

/// 7F2320 (E1): the force attack's: only another player's object (Obj_fieldPointer418X, the player, differs), with
/// 7F22E0's 7185B0 (round 20 atk20.c E1: 7185B0(target, the owner's player, 1); no 6FB880). F3-3: hiddenFromUs.
/// CSE_RA3_ATTACK_STEALTHCOND_OLD=1: Generals' forced test (ATTACK_CONTINUED_TARGET_FORCED) says not possible (F3-1)
Bool forceAttackNotAllowed( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	const Object *target = goalOf( state );
	if ( target == nullptr )
		return false;
	// (7F2320 to 7F2368, E2: the two players and 7185B0, nothing else.) One whose weapons cannot hit it any more, as a Striker-VX that has become a
	// Chopper-VX, gets its order back after the change (773E10 -> 76D5D0 -> 7D9F10 -> 787500 -> 76E840: 11, nothing asked) and gives up by its walk: no slot
	// reaches (7421B0), so 91 -> 1; no spot either (804620), so 85 asks for an attack path (82B930 -> 7A95F0 -> 786C80); that one asks the weapon's range alone,
	// not its AntiMask (747220): in range the path goes (786DBF: 6EFA70), and 7F51E0, 1 and 11 fail. Out of range it first goes there. The same at a place
	// (728540, 7F7A40). CSE_RA3_FORCE_CONDS_OLD=1: it gives up at once, wherever the target is, as before
	const char *xformAbortOld = CSE_LOGIC_ENV("CSE_RA3_TRANSFORM_ATTACK_ABORT_OLD");
	if ( RA3Pathfinder::ra3Rules4Game() && !stateOf112( CSE_LOGIC_ENV("CSE_RA3_FORCE_CONDS_OLD") ) && !(xformAbortOld != nullptr && xformAbortOld[0] == '1') )
	{
		const CanAttackResult res = obj->getAbleToUseWeaponAgainstTarget(
			ATTACK_CONTINUED_TARGET_FORCED, target, target->getPosition(), CMD_FROM_PLAYER );
		if ( res == ATTACKRESULT_NOT_POSSIBLE || res == ATTACKRESULT_INVALID_SHOT )
			return true;
	}
	if ( target->getControllingPlayer() == obj->getControllingPlayer() )
		return false;
	if ( !attackStealthCondOld() )
		return hiddenFromUs( target, obj );
	const AIUpdateInterface *ai = obj->getAI();
	return obj->getAbleToAttackSpecificObject( ATTACK_CONTINUED_TARGET_FORCED, target,
		ai ? ai->getLastCommandSource() : CMD_FROM_AI ) == ATTACKRESULT_NOT_POSSIBLE;
}

/// 7F25B0 (E1): the owner has no weapon, or it is not busy (6FED50)
Bool attackWeaponIdle( State *state, Int arg ) { return !weaponBusy( state->getMachineOwner() ); }

/// 81C350 (E1, with its argument): the goal object in the weapon set's reach (Slot_match52 from the owner's place with
/// the target's lead, 8044E0, 80DB80's aim direction; with the machine's +125 also 6DD370, with the argument also
/// 7FDA80). Ours: the current weapon's range (Weapon::isWithinAttackRange); the target template's +204 0x400 (a horde:
/// the owner's own target instead), +125 and the argument left out (not known)
/// IDA round 21 A item 10 (E1): a target that runs away (80DB80) with the template's +314 clear (F3-2: the weapon's
/// FinishAttackOnceStarted, weaponTemplate314): status 115 on -> false
/// (1 goes on moving while it fires), else the range with the target's lead point (Flag_Op: ours without).
/// CSE_RA3_ATTACK_FIREMOVE_OFF=1: no veto
/// CustomSageEngine (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT: r23_results_B 23.3.2, fa23.c E1: 81C350 = Slot_match52, 8044E0, then with the
/// machine's +125 6DD370(owner, t, w, 0, 0) (the view, uncached) and, with the argument, 7FDA80; +125 is 1 from every machine's
/// constructor and only 81FB00 (10, the attack on a blocker) clears it on its child) forward declarations and the scopes attackInRange
/// reads: garrisonInRange asks the F3 part only (it adds the rest itself: CSE_RA3_GARRISON_LOS_OLD as before); while 10 runs its
/// child (RA3WallGapState: onEnter / update) its owner's tests skip the view, with CSE_RA3_IN_RANGE_STEPS_OLD=1 only.
/// (81FB3C, E2) 81FB00 clears the +125 of the machine 10 is in, 8036B0's, not of its child's, and 81C350 (81C482), the one that reads it, is
/// asked on neither 8036B0's states nor with that machine: it changes nothing, the blocker's attack looks as any other
Bool losShotNew();
Bool lineOfSightClear( const Object *obj, const Object *target, const Weapon *weapon );
Bool lineOfSightCached( const Object *obj, const Object *target, const Weapon *weapon, UnsignedInt maxAge );	// (rules 4, E242 12-13, LOS_CACHE: below)
Bool mayStopHere( Object *obj );
static Bool anotherSlotReaches( const Object *obj, const Weapon *current, const Object *target, const Coord3D *place, const Coord3D *asIfAt = nullptr );
static Bool ridersReach( const Object *carrier, const Coord3D &from, const Object *target, const Coord3D *place, Bool nearToo = TRUE, const Coord3D *asIfAt = nullptr );
Bool attackViewBlocker( Object *obj, const Coord3D &from, const Object *target, const Coord3D &to, ObjectID *blocker, Bool aiMicro );
static Int s_inRangeF3Only = 0;
static const Object *s_wallAttackOwner = nullptr;
struct LosInRangeF3Only
{
	LosInRangeF3Only() { ++s_inRangeF3Only; }
	~LosInRangeF3Only() { --s_inRangeF3Only; }
};
struct LosWallAttackScope
{
	const Object *prev;
	explicit LosWallAttackScope( const Object *o ) : prev( s_wallAttackOwner ) { s_wallAttackOwner = o; }
	~LosWallAttackScope() { s_wallAttackOwner = prev; }
};

/// (81C350, E1) one that is both a ChaseWeapon and FinishAttackOnceStarted is let off the chase's rule. CSE_RA3_CHASE_WEAPON_OLD=1: the second is enough
static Bool chaseLetsOff( const Weapon *weapon )
{
	return weaponTemplate314( weapon ) && ( !stateOf112( CSE_LOGIC_ENV("CSE_RA3_CHASE_WEAPON_OLD") ) ||
		RA3WeaponTemplate::of( weapon->getTemplate() ).isRA3ChaseWeapon() );
}
/// (7F7660, E1) where one that runs away will be when the shot is out: it goes on the way it goes now, as fast as now, for the longest PreAttackDelay
/// and FiringDuration, a frame more, and the longest reload if the clip is empty
static Coord3D placeWhenShot( const Object *target, const Weapon *weapon )
{
	Coord3D there = *target->getPosition();
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( target );
	const RA3Mover *mover = ai != nullptr ? ai->getRA3Mover() : nullptr;
	if ( mover == nullptr )
		return there;
	const RA3WeaponTemplate &its = RA3WeaponTemplate::of( weapon->getTemplate() );
	UnsignedInt frames = its.getRA3TimeMax( RA3WeaponTemplate::RA3_TIME_PREATTACK ) + its.getRA3TimeMax( RA3WeaponTemplate::RA3_TIME_FIRING ) + 1;
	if ( its.getClipSize() > 0 && RA3Weapon::orNone( weapon ).ra3ClipRounds() == 0 )
		frames += its.getRA3TimeMax( RA3WeaponTemplate::RA3_TIME_RELOAD );
	Real way = mover->getLoco().speed * (Real)frames;
	if ( mover->getLoco().flags & RA3_LOCO_BACKWARDS )
		way = -way;
	const Coord3D *facing = target->getUnitDirectionVector2D();
	there.x += facing->x * way;
	there.y += facing->y * way;
	return there;
}
/** 81C350 (E1 + E2) in its steps: 1. the goal object (none: no); 2. it runs away (80DB80) and the weapon is not let off (chaseLetsOff): with
	MATCH_TARGETS_SPEED no; the place it will be at (7F7660) is handed on, but no slot looks at it: 7421B0 measures to the object's own place whenever it has an
	object (7422C0 to 7422C7); 3. one of its slots reaches (6F7E20), its riders too (8044E0); 4. the view (6DD370, no older than this frame), and with the
	argument 7FDA80. CSE_RA3_IN_RANGE_STEPS_OLD=1: attackInRangeOld */
static Bool attackInRangeOld( State *state, Int arg );
Bool attackInRange( State *state, Int arg )
{
	if ( !stateOf112( CSE_LOGIC_ENV("CSE_RA3_IN_RANGE_STEPS_OLD") ) )
		return attackInRangeOld( state, arg );
	const Object *obj = state->getMachineOwner();
	const Object *target = goalOf( state );
	const Weapon *weapon = firstInUse( obj );
	if ( target == nullptr || weapon == nullptr )
		return false;
	static const Int matchSpeed = ra3Status( "MATCH_TARGETS_SPEED" );
	if ( matchSpeed >= 0 && RA3WeaponStatuses::isOn( obj, matchSpeed ) && !attackFireMoveOff() && !chaseLetsOff( weapon ) && targetRunsAway( obj, target ) )
		return false;
	const Coord3D &here = *obj->getPosition();
	if ( !anySlotReaches( obj, nullptr, here, target, nullptr, TRUE ) || !ridersReach( obj, here, target, nullptr ) )
		return false;
	if ( s_inRangeF3Only > 0 || !losShotNew() )
		return true;
	return lineOfSightCached( obj, target, weapon, 0 ) && ( arg == 0 || mayStopHere( const_cast<Object *>( obj ) ) );
}

/// 81C350 as it was before (the lead, 75's; the view not asked under 10)
static Bool attackInRangeOld( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	const Object *target = goalOf( state );
	const Weapon *weapon = obj->getCurrentWeapon();
	if ( target == nullptr || weapon == nullptr )
		return false;
	// (f3d, IDA round 23 B 23.3.4, E1) Slot_match52 -> 7421B0: the anti-mask test (7138F0) before the range; a target
	// the current weapon's masks refuse is in reach only by another slot's weapon (otherSlotReaches). The original's
	// Hammer told to attack an aircraft never enters 91 and follows it in 1. CSE_RA3_ATTACK_ANTIMASK_OLD=1: not asked
	if ( !weaponAntiTakes( weapon, target ) )
		return otherSlotReaches( obj, weapon, target, obj->getPosition() ) && ridersReach( obj, *obj->getPosition(), target, nullptr );
	Coord3D ahead;
	const Coord3D *asIfAt = nullptr;
	static const Int matchSpeed = ra3Status( "MATCH_TARGETS_SPEED" );
	if ( !attackFireMoveOff() && matchSpeed >= 0 && !chaseLetsOff( weapon ) && targetRunsAway( obj, target ) )
	{
		if ( RA3WeaponStatuses::isOn( obj, matchSpeed ) )
			return false;
		// (81C350, E1) it is in reach when it will be there. CSE_RA3_CHASE_LEAD_OLD=1: when it is now
		if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_CHASE_LEAD_OLD") ) )
		{
			ahead = placeWhenShot( target, weapon );
			asIfAt = &ahead;
		}
	}
	// (f3d, IDA round 23 B 23.3.3) 7421B0's 725950, its object branch (CSE_RA3_RANGE_OBJ_OLD=1: Weapon's)
	if ( !objectInRange( weapon, obj, obj->getPosition(), target, TRUE, asIfAt ) && !anotherSlotReaches( obj, weapon, target, nullptr, asIfAt ) )
		return false;
	if ( !ridersReach( obj, *obj->getPosition(), target, nullptr, TRUE, asIfAt ) )
		return false;
	// CustomSageEngine (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT: r23_results_B 23.3.2, fa23.c E1; CSE_RA3_UNIT_LOS_SHOT_OLD) the rest of 81C350:
	// with the machine's +125 the view (6DD370 maxAge 0 -> 7F7990: lineOfSightClear) and, with the argument (1 -> 91 passes 1), 7FDA80
	// (mayStopHere): a unit whose view is blocked does not enter 91 (it stays in 1: the spot search, 85 -> 2000 -> 10 at a wall), and
	// leaves 91 when its weapon is idle (81C520). The HEAD left +125 and the argument out (not known then): with the view gate at the
	// request a blocked unit sat in 91 for ever (ai_demolish_wall, E200 cal1). Not in garrisonInRange's call (it adds them itself) nor
	// under 10 (its child's +125 cleared). =1: the range only, as before
	if ( s_inRangeF3Only > 0 || !losShotNew() || s_wallAttackOwner == obj )
		return true;
	// (rules 4, E242 12-13, L8 LOS_CACHE: 81C488-81C490 pushes 0, 0: 6DD370 with its cells, maxAge 0, E2) CSE_RA3_LOS_CACHE_OLD=1: computed
	return lineOfSightCached( obj, target, weapon, 0 ) && ( arg == 0 || mayStopHere( const_cast<Object *>( obj ) ) );
}

/// 81C520 (E1): no weapon or one not busy, and not in range (81C350)
Bool attackOutOfRange( State *state, Int arg )
{
	return !weaponBusy( state->getMachineOwner() ) && !attackInRange( state, arg );
}

/// 725950 for a point (IDA round 22 A change 4, f3e22.c E1; the base of 7471E0): the distance from the shooter's place
/// (from) to the point, 2D, less the owner's radius (558CC0, Object+288: our bounding circle; at least 0), squared
/// (the centres' with the template's +325: not known, not ours); the reach 713770 (the AttackRange less 5 with a height
/// term from the template's +12 / +16 / +20 and its +168, times the range bonus and the ammo's share: ours
/// Weapon::getAttackRange, R11.5, without the height term) less 5 again (the AttackRange less 10); too near when the
/// minimum range less 5 (6DED20; 0 with the owner's +132 0x80: not ours), squared, less 1 is above the distance
/// squared (747220 / 7471E0 pass 1); else in reach when the reach squared is at least the distance squared (a reach
/// below 0 squared, as the original). An object's 725950 (the edges, the MeleeWeapon layers, the height term) stays
/// Weapon::isWithinAttackRange (R11.5). CSE_RA3_ATTACK_RANGE_OLD=1: Weapon::isWithinAttackRange (from the owner) or
/// isGoalPosWithinAttackRange (from another place), as F3-2
Bool pointInRange( const Weapon *weapon, const Object *obj, const Coord3D *from, const Coord3D *at, Bool nearToo = TRUE )
{
	if ( attackRangeOld() )
		return from == obj->getPosition() ? weapon->isWithinAttackRange( obj, at )
			: weapon->isGoalPosWithinAttackRange( obj, from, nullptr, at );
	if ( !rangeObjOld() && RA3Weapon::ra3ReachOn() )
		return RA3Weapon::orNone(weapon).ra3ReachesFrom( obj, *from, nullptr, at, nearToo );
	const Real dx = from->x - at->x, dy = from->y - at->y;
	const Real d = sqrtf( dx * dx + dy * dy ) - obj->getGeometryInfo().getBoundingCircleRadius();
	Real distSqr = d < 0.0f ? 0.0f : d * d;
	// (f3d, IDA round 23 B 23.3.3, E1) UseCenterForRangeCheck (+325): the owner's own centre to the point, squared (2D,
	// no radius; the owner's place, not `from`, as the original); the reach 713770 with its height term (the point's
	// height less `from`'s: Weapon::getRA3Reach). CSE_RA3_RANGE_OBJ_OLD=1: as F3-3b
	if ( !rangeObjOld() && RA3WeaponTemplate::of(weapon->getTemplate()).isRA3UseCenterForRangeCheck() )
	{
		const Coord3D *own = obj->getPosition();
		distSqr = ( own->x - at->x ) * ( own->x - at->x ) + ( own->y - at->y ) * ( own->y - at->y );
	}
	const Real reach = ( rangeObjOld() ? weapon->getAttackRange( obj ) : RA3Weapon::orNone(weapon).getRA3Reach( obj, at->z - from->z ) ) - 5.0f;
	const Real least = RA3WeaponTemplate::of(weapon->getTemplate()).getRA3MinimumAttackRange();
	if ( least * least - 1.0f > distSqr )
		return false;
	return reach * reach >= distSqr;
}

/// (7421B0, E1) of a place it is asked whether the shooter's own place, the one it would shoot from, is under water, not the place shot at; and a weapon with
/// CheckStatusFlagsInRangeChecks (+301) reaches nothing while its owner has not the statuses for it (6FEB30).
/// CSE_RA3_POINT_WATER_FROM_OLD=1: the place shot at, and the statuses not asked here
static Bool slotAsks112() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_POINT_WATER_FROM_OLD") ); }
static Bool statusesReach( const Weapon *weapon, const Object *obj )
{
	const RA3WeaponTemplate &its = RA3WeaponTemplate::of( weapon->getTemplate() );
	return !slotAsks112() || !its.isRA3CheckStatusFlagsInRangeChecks() || its.ra3FiringStatusAllows( obj );
}
/// (6F7E20, E1) one of its slots, but the one that weapon is in, reaches from there with the weapon it has in use: an object, or else a place
static Bool anySlotReaches( const Object *obj, const Weapon *except, const Coord3D &from, const Object *target, const Coord3D *place, Bool nearToo = TRUE, const Coord3D *asIfAt )
{
	const RA3WeaponSet &set = RA3WeaponSet::of( obj );
	Int asked[ RA3_WEAPONSLOT_COUNT + 1 ], count = 0;		// (asked for each cell of a search: no vector)
	if ( except != nullptr )
		asked[ count++ ] = set.getRA3SlotIdOf( except->getWeaponSlot() );
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		if ( obj->getWeaponInWeaponSlot( (WeaponSlotType)i ) == nullptr )
			continue;
		const Int id = set.getRA3SlotIdOf( (WeaponSlotType)i );
		if ( std::find( asked, asked + count, id ) != asked + count )
			continue;
		asked[ count++ ] = id;
		const Weapon *weapon = set.ra3WeaponInUseOf( id, obj, target );
		if ( weapon != nullptr && statusesReach( weapon, obj ) &&
			( target != nullptr ? weaponAntiTakes( weapon, target ) && objectInRange( weapon, obj, &from, target, nearToo, asIfAt )
			: weaponPointAntiTakes( weapon, slotAsks112() ? &from : place ) && pointInRange( weapon, obj, &from, place, nearToo ) ) )
			return true;
	}
	return false;
}

/// (747260 of its current weapon, not by force, E1) whether this rider would shoot at that at all
static Bool riderTakes( const Object *rider, const Object *target )
{
	if ( rider->getCurrentWeapon() == nullptr )
		return true;		// (8044E0: one without a weapon in use is asked for its reach)
	const RA3Weapon &weapon = RA3Weapon::orNone( firstInUse( rider ) );
	if ( weapon.getStatus() == OUT_OF_AMMO && !weapon.getAutoReloadsClip() )
		return false;
	return ( weapon.ra3MarkTo( nullptr ) != INVALID_ID || weaponAntiTakes( &weapon, target ) ) &&
		!RA3WeaponTemplate::of( weapon.getTemplate() ).ra3EffectsRefuse( target, rider, 0, FALSE );
}

/// RIDERS_REACH (8044E0, E1): a carrier is in reach only when each of its armed riders is, from where the carrier is or would be, whether the
/// riders may fire out or not. Not asked: of an IMMOBILE carrier or a HORDE; for a rider with NO_ATTACK, for one that would not shoot at that object.
/// CSE_RA3_RIDERS_REACH_OLD=1: the carrier alone, as before
static Bool ridersReach( const Object *carrier, const Coord3D &from, const Object *target, const Coord3D *place, Bool nearToo, const Coord3D *asIfAt )
{
	const ContainModuleInterface *contain = carrier->getContain();
	if ( contain == nullptr || contain->getContainCount() == 0 || carrier->isKindOf( KINDOF_IMMOBILE ) )
		return true;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RIDERS_REACH_OLD");
	if ( !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ) )
		return true;
	const ContainedItemsList *riders = contain->getContainedItemsList();
	if ( riders == nullptr || RA3GameObjectTemplate::isNamedKindOf( carrier->getTemplate(), "HORDE" ) )
		return true;
	for ( const Object *rider : *riders )
	{
		if ( rider->testStatus( OBJECT_STATUS_NO_ATTACK ) || !rider->hasAnyWeapon() || ( target != nullptr && !riderTakes( rider, target ) ) )
			continue;
		if ( rider->getAI() == nullptr || !anySlotReaches( rider, nullptr, from, target, place, nearToo, asIfAt ) || !ridersReach( rider, from, target, place, nearToo, asIfAt ) )
			return false;
	}
	return true;
}

/// SPOT_ANY_SLOT (804620 -> 6F7E20, E1): wherever it is asked whether an object could attack from a place, each slot is, with the weapon it has in use.
/// CSE_RA3_SPOT_ANY_SLOT_OLD=1, Command & Conquer 3's and Kane's Wrath's: mostly the current weapon alone
static Bool everySlotAsked()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SPOT_ANY_SLOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

/// (820980, 820050) an object, from where it stands: its slots, then its riders
static Bool reachesFromHere( const Object *obj, const Weapon *current, const Object *target )
{
	const Coord3D &here = *obj->getPosition();
	return ( everySlotAsked() ? anySlotReaches( obj, nullptr, here, target, nullptr ) : current->isWithinAttackRange( obj, target ) ) &&
		ridersReach( obj, here, target, nullptr );
}

/// ANY_SLOT_REACH (6F7E20, E1): every slot is asked, each for the weapon it has in use; one that reaches is enough. Here the slots but the
/// current weapon's: an object, or else a place. Before (=1): at a place the current weapon alone; at an object another's only when the current
/// one cannot take it
static Bool anotherSlotReaches( const Object *obj, const Weapon *current, const Object *target, const Coord3D *place, const Coord3D *asIfAt )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ANY_SLOT_REACH_OLD");
	if ( !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ) )
		return false;
	return anySlotReaches( obj, current, *obj->getPosition(), target, place, TRUE, asIfAt );
}

/// 81C5E0 (8233C0's 92 -> 1; IDA round 21 A item 13, E1: !81C560): not (the point in the weapon set's reach and a clear
/// line to it, 10 above it: Gate_add10, skipped for the weapons with the template flags 6DC390 / 6DC380). No busy test.
/// Ours: the current weapon's range (F3-3b: pointInRange); the clear line: placeInView
static Bool placeInView( const Object *obj, const Weapon *weapon, const Coord3D *at )
{
	// PLACE_VIEW (7F7A40, 719790; E1): not of a MeleeWeapon or a ContactWeapon; an armed owner is left with the cells' view (as at an object:
	// lineOfSightClear). Before (=1): not asked
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PLACE_VIEW_OLD");
	const RA3WeaponTemplate &t = RA3WeaponTemplate::of(weapon->getTemplate());
	if ( !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ) || t.isRA3MeleeWeapon() || t.isRA3ContactWeapon() )
		return true;
	Coord3D over = *at;
	over.z += 10.0f;
	ObjectID blocker = INVALID_ID;
	return !attackViewBlocker( const_cast<Object *>( obj ), *obj->getPosition(), nullptr, over, &blocker, false );
}

Bool attackPositionOutOfRange( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	const Weapon *weapon = firstInUse( obj );
	const Coord3D *goalPos = SageStateKernel::point( *state->getMachine() );
	if ( slotAsks112() )	// (81C560, E1)
		return !( weapon != nullptr && anySlotReaches( obj, nullptr, *obj->getPosition(), nullptr, goalPos, TRUE ) &&
			ridersReach( obj, *obj->getPosition(), nullptr, goalPos ) && placeInView( obj, weapon, goalPos ) );
	return !( weapon != nullptr && ( ( weaponPointAntiTakes( weapon, goalPos ) && pointInRange( weapon, obj, obj->getPosition(), goalPos ) ) ||
			anotherSlotReaches( obj, weapon, nullptr, goalPos ) ) &&
		ridersReach( obj, *obj->getPosition(), nullptr, goalPos ) && placeInView( obj, weapon, goalPos ) );
}

/// 7D1670 (E1), of a place: in another dome than its own, or one of the two in none
static Bool placeInOtherZone( const Object *obj, const Coord3D *place )
{
	return RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_PLACE_ZONE_OLD") ) && obj != nullptr && place != nullptr &&
		RA3EncloseUpdate::placeInOtherZone( obj, *place );
}

/// 7F22B0 (8233C0's 92 -> 9999; IDA round 22 A 22.1.1 / change 9, f3e22.c E1 for its structure, E0 for what the
/// regions are): owner && 7D1670(owner, the machine's point, 0, 1): with registry 52 (CD8D08) on, the owner's body
/// (+828, vt+208) region id (not 999999) differs from the point's (its grid cell's flag 0x20000 -> 7C3880's tree of
/// registry 52, else 0); the same veto is in Gate_or3 83AEE0. Ours: RA3EncloseUpdate::placeInOtherZone
/// (CSE_RA3_PLACE_ZONE_OLD=1: never). IDA round 23 B 23.4.1 (f3e23.c E1, classes.tsv E2): registry 52 is EncloseBehavior's enclosures (7D8C40
/// from its destructor 7DB7B0; EnclosureRadius): the region is the enclosure an object or a point is in, and with no
/// EncloseBehavior object its switch is 0. CSE_RA3_ATTACK_REGION_OLD=1:
/// the owner not able to attack at all (Object::isAbleToAttack, F3-1)
/// POINT_CONDS (C5A7D8, 7F22B0 to 7F22DC, E2): 92 asks 81C5E0 and the domes, in this order, and no more; that no weapon of its takes the ground is said by
/// 81C5E0 (6F7E20: 1), 759DF0 never lets it fire, and 1 ends the attack as it asks for its way: in the weapon's range it gets none (786C80: 728540, 7F7A40;
/// see forceAttackNotAllowed). CSE_RA3_POINT_CONDS_OLD=1: the attack is over at once, in range or not, asked first
static Bool pointConds112() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_POINT_CONDS_OLD") ); }
Bool attackPositionNotAllowed( State *state, Int arg )
{
	const char *waterAntiOld = CSE_LOGIC_ENV("CSE_RA3_WATER_ANTIMASK_SWEEP_OLD");
	if ( TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !pointConds112() &&
	     !(waterAntiOld != nullptr && waterAntiOld[0] == '1') )
	{
		if ( !anySlotTakesPoint( state->getMachineOwner(), SageStateKernel::point( *state->getMachine() ) ) )
			return true;
	}
	if ( placeInOtherZone( state->getMachineOwner(), SageStateKernel::point( *state->getMachine() ) ) )
		return true;
	if ( !attackRegionOld() )
		return false;
	return !state->getMachineOwner()->isAbleToAttack();
}

/// 81FCC0's 91 (C5A720)
const SageFsm::CondDef ATTACK_AIM_CONDS[] =
{
	{ &attackRelationshipChanged, (StateID)EXIT_MACHINE_WITH_SUCCESS, 0, "relationship changed (7F2610)" },
	{ &attackTargetGone,          2040,                               0, "target gone (80DB20)" },
	{ &attackNotAllowed,          (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "may not attack (7F22E0)" },
	{ &attackOutOfRange,          1,                                  0, "out of range, weapon idle (81C520)" },
};
/// 81FCC0's 1 (C5A6D0)
const SageFsm::CondDef ATTACK_MOVE_CONDS[] =
{
	{ &attackRelationshipChanged, 86,                                 0, "relationship changed (7F2610)" },
	{ &attackTargetGone,          111,                                0, "target gone (80DB20)" },
	{ &attackNotAllowed,          (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "may not attack (7F22E0)" },
	{ &attackInRange,             91,                                 1, "in range (81C350)" },
};
/// 81FCC0's 8 (C5A6AC)
const SageFsm::CondDef ATTACK_BUSY_CONDS[] =
{
	{ &attackWeaponIdle,          (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "weapon idle (7F25B0)" },
};
/// 8203C0's 91 (C5A898)
const SageFsm::CondDef FORCE_ATTACK_AIM_CONDS[] =
{
	{ &attackTargetGone,          (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "target gone (80DB20)" },
	{ &forceAttackNotAllowed,     (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "may not attack (7F2320)" },
	{ &attackOutOfRange,          1,                                  0, "out of range, weapon idle (81C520)" },
};
/// 8203C0's 1 (C5A858)
const SageFsm::CondDef FORCE_ATTACK_MOVE_CONDS[] =
{
	{ &attackTargetGone,          (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "target gone (80DB20)" },
	{ &forceAttackNotAllowed,     (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "may not attack (7F2320)" },
	{ &attackInRange,             91,                                 1, "in range (81C350)" },
};
static Bool attackPositionAimNotAllowedFirst( State *state, Int arg )
{
	const char *strictOld = CSE_LOGIC_ENV("CSE_RA3_POINT_ANTIMASK_STRICT_OLD");
	if ( !(strictOld != nullptr && strictOld[0] == '1') && !pointConds112() )
		return attackPositionNotAllowed( state, arg );
	return false;
}

/// 8233C0's 92 (C5A7D8, round 11 E2)
const SageFsm::CondDef ATTACK_POSITION_AIM_CONDS[] =
{
	{ &attackPositionAimNotAllowedFirst, (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "may not attack point (0x00759DF0)" },
	{ &attackPositionOutOfRange,         1,                                  0, "out of range, weapon idle (81C5E0)" },
	{ &attackPositionNotAllowed,         (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "may not attack (7F22B0)" },
};

//-------------------------------------------------------------------------------------------------
// (rules 4, F3-1) the attacks' states and machines (IDA round 20 C 20.5.2 / 20.5.4, atk20.c, E1; the machines' rows:
// state_defs_r20.tsv E1, round 11 b1 state_defs.tsv E2 for the inline 8233C0 and the child-of-child 8036B0)
//-------------------------------------------------------------------------------------------------

/// the rows' param of 91 / 92 and 1: which attack (8203C0's force the turret's target as forced)
enum { AIM_OBJECT = 0, AIM_FORCE_OBJECT = 1, AIM_POSITION = 2 };

/// 717480 (IDA round 21 A item 2, fire21.c E1): the AI's target (AI+1156, 831880) and every weapon slot's turret
/// (6F8A20 over the weapon set, owner+892); nullptr clears both. Ours: the AI's current victim and the current weapon's
/// turret (Generals' TurretAI keeps a target only for the current weapon's turret); the turret not with
/// CSE_RA3_ATTACK_FIRE_OFF=1
void setAttackTarget( Object *obj, Object *victim, Bool force )
{
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr )
		return;
	// (717480, E1) no target: also its passengers' and all its slots'. CSE_RA3_TARGET_GONE_OLD=1: its own and its turrets' only, as before
	if ( victim == nullptr && stateOf112( CSE_LOGIC_ENV("CSE_RA3_TARGET_GONE_OLD") ) )
	{
		takeTargetAway( obj );
		return;
	}
	if ( ai->getCurrentVictim() != victim || RA3TargetRecord::on() )
		ai->setCurrentVictim( victim );
	if ( attackFireOff() )
		return;
	const WhichTurretType tur = ai->getWhichTurretForCurWeapon();
	if ( tur != TURRET_INVALID )
		ai->setTurretTargetObject( tur, victim, force );
	// CustomSageEngine (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM: 717480 gives the target to every slot's turret, not looking at
	// its arc, R51C-29-2, E1 + E2) the slot turrets too (RA3AIUpdateInterface::ra3SetSlotTurretTargets; none made with CSE_RA3_SLOT_TURRET_AIM_OLD=1)
	RA3AIUpdateInterface::fromAI(ai)->ra3SetSlotTurretTargets( victim, force );
}

/// a base slot's aim (759DF0's slot vt+0x40 for a base slot, 712EE0; IDA round 21 A item 1, E1): the angle from the
/// facing to the target within the template's +28 (AcceptableAimDelta), at least 0.035; less the template's +32 (AimDirection, more than 0);
/// 0.30 with the owner's +620 bit 8 (HELD)
Bool bodyAimed( const Object *obj, const Coord3D *at )
{
	const Weapon *weapon = obj->getCurrentWeapon();
	Real tolerance = weapon ? weapon->getAimDelta() : 0.0f;
	if ( tolerance < 0.035f )
		tolerance = 0.035f;
	// CustomSageEngine (rules 4, E148 12-05, HELD aim: 712EE0's 0.30 (BE704C) with the owner's +620 bit 8 = HELD, E1; as AIStates' three
	// places, 5b891fbbf) a HELD owner's tolerance at least 0.3 rad. CSE_RA3_HELD_BODYAIM_OLD=1: as before
	{
		const char *heldOld = CSE_LOGIC_ENV("CSE_RA3_HELD_BODYAIM_OLD");
		if ( tolerance < 0.3f && RA3Pathfinder::ra3Rules4Game() && !( heldOld != nullptr && heldOld[0] == '1' ) &&
			 obj->isDisabledByType( DISABLED_HELD ) )
			tolerance = 0.3f;
	}
	Real off = ThePartitionManager->getRelativeAngle2D( obj, at );
	// AIM_DIRECTION (712EE0, E1). Before (=1): not taken off
	const char *directionOld = CSE_LOGIC_ENV("CSE_RA3_AIM_DIRECTION_OLD");
	const Real aside = weapon ? RA3WeaponTemplate::of(weapon->getTemplate()).getRA3AimAside() : 0.0f;
	if ( aside > 0.0f && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( directionOld != nullptr && directionOld[0] == '1' ) )
		off = normalizeAngle( off - aside );
	return fabs( off ) <= tolerance;
}

void weaponSetFireNow( Object *obj, Object *victim, const Coord3D *pos );	// (rules 4, E192 12-07, FIRE_ROUND: below)
Bool attackViewBlocker( Object *obj, const Coord3D &from, const Object *target, const Coord3D &to, ObjectID *blocker, Bool aiMicro );
Bool losShotBlocks( const Object *obj, const Object *victim, const Weapon *weapon );	// (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT: below)

/// (F3 old way 3) the firing. IDA round 21 A item 1 (fire21.c, E1): no Red Alert 3 state fires; each frame the weapon
/// set (WeaponSetUpdate 6F7B30 -> each slot's 7AD200 -> 759DF0) gives a slot's weapon its fire request when (a) the slot
/// has a target: a base slot the AI's (AI+1156; else the weapon set's), a turret slot its TurretAI's; (b) the owner's
/// gates (status bit 5, +188 0x30, 6FB7A0, Owner_gate620: not ours); (c) an object in range (747220) unless the weapon
/// is busy (6FED50), then 6DD370 / 747260 (not ours); (d) aimed: a base slot's body (bodyAimed; the horde / template
/// +192 skips not ours), a turret slot's TurretAI at its target; (e) Mask_gate7 and the template's +264 filter (not
/// ours); the weapon's own machine fires on the request. The attack states only give the target (717480) and turn or
/// move. Ours: the roots 10 / 11 / 9 run this after their child each frame (the original's weapon set runs for every
/// object, attacking or not; who gives root 10 its AI target: round 21 open, ours this, the child machine's goal), with
/// Generals' weapon code: the AI's target and the current weapon's turret (setAttackTarget), which aims and fires by
/// itself; else, the body aimed and in range (unless busy), the current weapon fires when it is ready (after its
/// aiming, S3-2's ra3WantsPreFire). Status 27 is read by nobody (round 21 A item 3). CSE_RA3_ATTACK_FIRE_OFF=1: never.
/// F3-3 (IDA round 22 A 22.2.1 / change 13, tgt22.c E1): AIUpdate's update (7D9F10) runs the AI target record's own
/// upkeep 837E90 on AI+1156 each frame, which looks for a target only when it has none (7FE520). Ours: the AI's target
/// written only when it has none (the root's goal; with RA3TargetRecord on 837E90's choice), the turret kept on it, the firing
/// at it. IDA round 23 B 23.4.3 (f3e23.c E1): 837E90 only writes the record (8316F0 / 8318D0 / 831810 / 835610), it
/// issues no command (the original's "source 2" attack is no order); 759DF0 fires at the record's target directly (the
/// slot's vt+0x38 = 6F8930), so an idle unit fires at it too (confirmed in direction; the choice itself stays ours).
/// CSE_RA3_ATTACK_VICTIM_OLD=1: the AI's target the goal each frame and the firing at the goal (F3-1)
/// (PICK_STAYS) the records hold that target already; only a turret that has none is told of it
static void tellTurretsWithoutRecord( AIUpdateInterface *ai, Object *victim, Bool force )
{
	const WhichTurretType tur = ai->getWhichTurretForCurWeapon();
	for ( Int i = 0; i < MAX_TURRETS; ++i )
	{
		const RA3TurretAI *turret = RA3AIUpdateInterface::fromAI(ai)->ra3TurretOf( (WhichTurretType)i );
		if ( turret != nullptr && turret->ra3TargetRecord() == nullptr && ( i == (Int)tur || turret->isRA3SlotTurret() ) )
			ai->setTurretTargetObject( (WhichTurretType)i, victim, force );
	}
}

static Bool rauGunshipFsmOn()
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *gunshipOld = CSE_LOGIC_ENV("CSE_RAU_GUNSHIP_FSM_OLD");
	return !(compatOld && compatOld[0] == '1') && !(gunshipOld && gunshipOld[0] == '1');
}

void weaponSetFire( Object *obj, Object *victim, const Coord3D *pos, Bool force )
{
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr || ( victim == nullptr && pos == nullptr ) || attackFireOff() )
		return;
	if ( victim == nullptr && RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3AssistDropped( obj ) )
		return;		// (72AD40 -> 835720) its place was taken from it (RA3AttackAssistResponseBehavior::assistOff)
	if ( victim && attackVictimOld() )
		setAttackTarget( obj, victim, force );
	else if ( victim )
	{
		// CustomSageEngine (rules 4, E202 12-07, 8b-3 ASSIST_EXACT: R47T-9..-11, E2 + E3) a not-enemy target an assist's stop cleared (72AD40's
		// 717480(responder, 0)) is not taken back from the goal: the responder stays in its attack without a target, not charging, till its
		// next command (837E90's choice takes no ally). CSE_RA3_ASSIST_EXACT_OLD=1: never set
		// (E249 12-13, the third cycle's group 2 no. 20 L9: R49B-12, 72AD40 / 7FBC90, E1 + E2: the slots' record is written by a command's
		// entry only; R49T-9, t26 f9819 / 9948, E3: none till the player's order) not taken back till the next command: the original's,
		// settled
		if ( ai->getCurrentVictim() == nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3AssistDropped( victim ) )
			return;
		const Bool held = ai->getCurrentVictim() != nullptr && RA3TargetRecord::pickStays();
		if ( ai->getCurrentVictim() == nullptr )
			ai->setCurrentVictim( victim );
		victim = ai->getCurrentVictim();
		if ( victim == nullptr )
			return;
		if ( held )
			tellTurretsWithoutRecord( ai, victim, force );
		else
			setAttackTarget( obj, victim, force );
	}
	Weapon *weapon = obj->getCurrentWeapon();
	if ( weapon == nullptr )
		return;
	if ( victim == nullptr && pos != nullptr )
	{
		const char *multiPosOld = CSE_LOGIC_ENV("CSE_RA3_MULTI_TURRET_POS_OLD");
		const Bool allowMultiPos = RA3TurretAI::ra3SlotTurretsOn() && !(multiPosOld != nullptr && multiPosOld[0] == '1');
		const SageMachine *root = dynamic_cast<const SageMachine *>( ai->getRootStateMachine() );
		if ( allowMultiPos || ( rauGunshipFsmOn() && root != nullptr && root->getMode() == 16 ) )
			RA3AIUpdateInterface::fromAI(ai)->ra3SetSlotTurretTargetPositions( pos );
	}
	const WhichTurretType tur = ai->getWhichTurretForCurWeapon();
	if ( tur != TURRET_INVALID )
	{
		if ( victim == nullptr )
			ai->setTurretTargetPosition( tur, pos );
		return;
	}
	// CustomSageEngine (rules 4, E192 12-07, FIRE_ROUND: claude_docs/pkg_fireround_1207.md; CSE_RA3_FIRE_ROUND_OLD) the target given (717480, the
	// AI's part) above; the request and the shot are the weapon set's (759DF0 in 7AD200, phase 2: r48_result_A 1, E1 + E2): asked in
	// the object's own AI update they are noted and run in the fire round after phase 2 (RA3AIUpdateInterface::ra3RunFireRound); else now
	if ( RA3AIUpdateInterface::fromAI(ai)->ra3QueueWeaponSetFire( victim, pos ) )
		return;
	weaponSetFireNow( obj, victim, pos );
}

/// CustomSageEngine (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM: 759DF0's aim is its slot's, 759FE9-759FF5 slot vt+0x40; a turret
/// slot's 6DBFF0 -> 835540, E2) the current weapon aimed at the victim: in a slot a slot turret aims (the Riptide's torpedo at a submarine) that
/// turret aimed (RA3AIUpdateInterface::ra3SlotTurretAimedAt); else the body (bodyAimed, 712EE0), as before; at
/// a point the slot turret, too (ra3SlotTurretAimedAtPos). With CSE_RA3_SLOT_TURRET_AIM_OLD=1 no slot turret: the body, as before
static Bool weaponSetSlotAimed( Object *obj, Object *victim, const Coord3D *pos )
{
	WeaponSlotType wslot = PRIMARY_WEAPON;
	AIUpdateInterface *ai = obj->getAI();
	// (6DBFF0 -> 835540) a turret's own slot: its turret is on the target
	const WhichTurretType mine = ai != nullptr ? ai->getWhichTurretForCurWeapon() : TURRET_INVALID;
	const RA3TurretAI *turret = mine != TURRET_INVALID ? RA3AIUpdateInterface::fromAI(ai)->ra3TurretOf( mine ) : nullptr;
	if ( turret != nullptr && turret->ra3FiresAt( victim, pos ) )
		return TRUE;
	if ( turret != nullptr && turret->ra3SpeaksForSlot() )
		return FALSE;
	if ( victim != nullptr && ai != nullptr && obj->getCurrentWeapon( &wslot ) != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3HasSlotTurretFor( wslot ) )
		return RA3AIUpdateInterface::fromAI(ai)->ra3SlotTurretAimedAt( wslot, victim );
	if ( victim == nullptr && pos != nullptr && ai != nullptr )
	{
		const char *multiPosOld = CSE_LOGIC_ENV("CSE_RA3_MULTI_TURRET_POS_OLD");
		const Bool allowMultiPos = RA3TurretAI::ra3SlotTurretsOn() && !(multiPosOld != nullptr && multiPosOld[0] == '1');
		const SageMachine *root = dynamic_cast<const SageMachine *>( ai->getRootStateMachine() );
		if ( ( allowMultiPos || ( rauGunshipFsmOn() && root != nullptr && root->getMode() == 16 ) ) &&
		     obj->getCurrentWeapon( &wslot ) != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3HasSlotTurretFor( wslot ) )
			return RA3AIUpdateInterface::fromAI(ai)->ra3SlotTurretAimedAtPos( wslot, pos );
	}
	return bodyAimed( obj, victim ? victim->getPosition() : pos );
}

/// (759DF0, E1) CSE_RA3_SLOT_REQUEST_OLD=1: a point out of reach or out of sight, a target its weapon does nothing to and the aim of a squad and of
/// infantry in a building as before
static Bool slotRequestOf112() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_SLOT_REQUEST_OLD") ); }

/// (759DF0) no aim is asked of a HORDE, nor of infantry INSIDE_GARRISON
static Bool slotNeedsNoAim( const Object *obj )
{
	return slotRequestOf112() && ( RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ) ||
		( obj->isKindOf( KINDOF_INFANTRY ) && RA3WeaponStatuses::isOn( obj, "INSIDE_GARRISON" ) ) );
}

/// (759DF0) a point: in reach (7471E0, busy or not) and seen (7F7A40: ten above it; a MeleeWeapon and a ContactWeapon see it always); an object: 747260, one of
/// its classes (unless the weapon is turned on an armour's owner, +60) and not refused by all its effects
static Bool slotTakes( const Weapon *weapon, Object *obj, const Object *victim, const Coord3D *pos )
{
	const RA3WeaponTemplate &tmpl = RA3WeaponTemplate::of( weapon->getTemplate() );
	// (747260, E1) an empty weapon that does not reload by itself asks for no shot at an object. CSE_RA3_SLOT_EMPTY_OLD=1: it does
	if ( victim != nullptr && weapon->getStatus() == OUT_OF_AMMO && !weapon->getAutoReloadsClip() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_SLOT_EMPTY_OLD") ) )
		return FALSE;
	if ( victim != nullptr )
		return ( RA3Weapon::orNone(weapon).ra3MarkTo( nullptr ) != INVALID_ID || weaponAntiTakes( weapon, victim ) ) &&
			!tmpl.ra3EffectsRefuse( victim, obj, 0, RA3WeaponStatuses::isOn( obj, "FORCE_ATTACKING" ) );
	if ( !pointInRange( weapon, obj, obj->getPosition(), pos ) )
		return FALSE;
	if ( tmpl.isRA3MeleeWeapon() || tmpl.isRA3ContactWeapon() )
		return TRUE;
	Coord3D above = *pos;
	above.z += 10.0f;
	ObjectID blocker = INVALID_ID;
	return !attackViewBlocker( obj, *obj->getPosition(), nullptr, above, &blocker, FALSE );
}

/// (rules 4, E192 12-07, FIRE_ROUND) weaponSetFire's second half, as it was: the owner's gates, the body's aim, the range, the move gate,
/// the request, the PreFire and the shot; from weaponSetFire (now) or from the fire round (RA3FireRound::fireNow)
void weaponSetFireNow( Object *obj, Object *victim, const Coord3D *pos )
{
	Weapon *weapon = obj->getCurrentWeapon();
	if ( weapon == nullptr )
		return;
	// CustomSageEngine (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC: R47A-2 759DF0's first gate 759DFA, +0x5C == -1 -> 0, E2; R48T-14, E3) a weapon the
	// notify tail left without its target: no fire request, no PreFire, no shot (Weapon::ra3TargetLost). =1: never lost. First 75A070 at
	// the target this request is for (the root's victim or point: a point after an object, the attack on the ground, finds it again;
	// e202dg2: our AI keeps its victim while root 9 attacks a point, so the AI update's look alone misses it)
	RA3Weapon::orNone(weapon).ra3SyncAt( obj, victim, pos );
	// CustomSageEngine (rules 4, E221 12-12, 10'-a PREFIRE_ABORT: R49B-11, 75A070 clears the request latch of every weapon when the target changes, E1 +
	// E2) a request at another target ends the weapon set's own PreFire now (Weapon::ra3PreFireRetarget). =1: nothing
	RA3Weapon::orNone(weapon).ra3PreFireRetarget( obj, victim, pos );
	if ( RA3Weapon::orNone(weapon).ra3TargetLost() )
		return;
	// CustomSageEngine (rules 4, E148 12-04, WP9; IDA round 21 A item 1: 759DF0's owner gate "status bit 5" = NO_ATTACK, E1; t26-j E3: a Tank
	// Bounty Hunter in its hole (NO_ATTACK, IN_SPIDER_HOLE) does not fire, it reloads) no fire request while the owner has
	// NO_ATTACK (Red Alert 3's, mirrored on the engine's). A turret's weapon as well: it is fired by RA3FireRound::fireNow,
	// which comes here. CSE_RA3_HOLE_NOATTACK_OLD=1: as before
	{
		const char *holeOld = CSE_LOGIC_ENV("CSE_RA3_HOLE_NOATTACK_OLD");
		if ( RA3Pathfinder::ra3Rules4Game() && !( holeOld != nullptr && holeOld[0] == '1' ) && obj->testStatus( OBJECT_STATUS_NO_ATTACK ) )
			return;
	}
	// CustomSageEngine (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_NOFIRE: R51-05 = R51A-17, 759DF0's third gate 759E21-759E36, E2) thrown
	// or lying (MC 228 / 229): no fire request, the exit of NO_ATTACK's (RA3ObjectExtension::knockHoldsFire). CSE_RA3_KNOCK_NOFIRE_OLD=1: as before
	if ( RA3ObjectExtension::knockHoldsFire(obj) )
		return;
	// CustomSageEngine (rules 4, Route 1 R1-2 TURRET_ABILITY_ACTIVE: 0x759DF0 -> 0x6FB7A0(owner, slot->getTurretChooser()), E1 + E2)
	{
		WeaponSlotType curSlot = PRIMARY_WEAPON;
		(void)obj->getCurrentWeapon( &curSlot );
		if ( obj->getAI() != nullptr )
		{
			if ( !RA3AIUpdateInterface::fromAI(obj->getAI())->ra3WeaponSlotAllowsFireInAbility( curSlot ) )
				return;
		}
		else if ( RA3TurretAI::ra3AbilityActiveOn() && RA3WeaponStatuses::isOn( obj, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" ) )
			return;
	}
	// CustomSageEngine (rules 4, E275 12-18, FIRE_STATUS: WPN-6, 759DF0 -> 6FEB30, E1 + E2) weapon firing status gate on shooter
	if ( !RA3WeaponTemplate::of(weapon->getTemplate()).ra3FiringStatusAllows( obj ) )
		return;
	if ( victim == nullptr && pos != nullptr )
	{
		const char *strictOld = CSE_LOGIC_ENV("CSE_RA3_POINT_ANTIMASK_STRICT_OLD");
		// (759E83-759E92, E2) ground or water in its RequiredAntiMask, either of them, whatever is there
		const Bool either = RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_POINT_REQUEST_MASK_OLD") );
		if ( !(strictOld != nullptr && strictOld[0] == '1') && ( either ?
			( weapon->getAntiMask() & ( WEAPON_ANTI_GROUND | WEAPON_ANTI_LAND | WEAPON_ANTI_WATER ) ) == 0 : !weaponPointAntiTakes( weapon, pos ) ) )
			return;
	}
	if ( slotRequestOf112() && !slotTakes( weapon, obj, victim, pos ) )
		return;
	if ( !slotNeedsNoAim( obj ) && !weaponSetSlotAimed( obj, victim, pos ) )	// (E254, SLOT_TURRET_AIM: a slot turret's aim, else the body's)
		return;
	// (f3d, IDA round 23 B 23.3.3) the first request's range: 747220 = 725950's object branch, as 81C350's
	if ( !weaponBusy( obj ) && ( victim ? !objectInRange( weapon, obj, obj->getPosition(), victim )
		: !pointInRange( weapon, obj, obj->getPosition(), pos ) ) )
		return;
	// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-1; 759DF0, E1 + E2) moving without CanFireWhileMoving / MeleeWeapon:
	// no fire request this frame (the gate each frame, R44C-18); the body keeps turning. CSE_RA3_FIREMOVE_OLD=1: as before
	if ( RA3Weapon::orNone(weapon).ra3MoveGateBlocks( obj ) )
		return;
	// CustomSageEngine (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT: R47A-9 759DF0's object branch asks 6DD370 -> 7F7990 after its range gate, E1 +
	// E2; R48A-22 the gate at the request, E1 + E2; CSE_RA3_UNIT_LOS_SHOT_OLD) the view to an object target blocked: no fire request
	// (no PreFire, no shot) this frame (losShotBlocks). =1: as before
	if ( victim && losShotBlocks( obj, victim, weapon ) )
		return;
	// (PLACE_VIEW: 759DF0's place branch asks 7F7A40, busy or not, E1) nor for a place out of view
	if ( victim == nullptr && pos != nullptr && !placeInView( obj, weapon, pos ) )
		return;
	// CustomSageEngine (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME: R48A-20 78B5F0, E1; R48T-16, E3) an interleaved slot's weapon in its
	// Reload is not picked: no request (Weapon::ra3InterleaveHolds). CSE_RA3_INTERLEAVE_NEXTFRAME_OLD=1: as before
	if ( RA3Weapon::orNone(weapon).ra3InterleaveHolds( obj ) )
		return;
	RA3Weapon::orNone(weapon).ra3NoteRequest();	// (round 24 D 24.7 (a): 759DF0 held, in any weapon state)
	// SHOT_GOES (7AD200, E1): all it does is ask; the weapon's next step fires it (RA3Weapon::ra3ReadyStep)
	if ( RA3AIUpdateInterface::of( obj ) != nullptr && RA3AIUpdateInterface::of( obj )->ra3ShotsGo() )
	{
		RA3Weapon::orNone(weapon).ra3Ask( victim, pos );
		return;
	}
	if ( weapon->getStatus() != READY_TO_FIRE )
		return;
	// CustomSageEngine (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME: 7AD200 sets the request after the machines, E1) an interleaved slot's
	// request new this frame: its Ready sees it the next frame. CSE_RA3_INTERLEAVE_NEXTFRAME_OLD=1: as before
	if ( RA3Weapon::orNone(weapon).ra3InterleaveFresh( obj ) )
		return;
	// (7AD200: the weapons' machines first, then 759DF0's request, which 75A460 reads in the next update, E1) one just asked for fires in the next, if it aims
	// first or not. CSE_RA3_REQUEST_NEXT_OLD=1: at once when it does not aim, as before
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_REQUEST_NEXT_OLD") ) && !RA3Weapon::orNone(weapon).ra3AskedBefore() )
		return;
	if ( victim && RA3Weapon::orNone(weapon).ra3WantsPreFire( victim, obj ) )
	{
		// (round 24 D 24.7 (a)) the request a frame before its PreFire (Weapon::ra3PreFireRequestMatured)
		if ( !RA3Weapon::orNone(weapon).ra3PreFireRequestMatured( obj, victim ) )
			return;
		weapon->preFireWeapon( obj, victim );
		RA3Weapon::orNone(weapon).ra3MarkPreFireBySet();	// CustomSageEngine (rules 4, E221 12-12, 10'-a PREFIRE_ABORT) the weapon set's own: the step fires it when due
		if ( weapon->getStatus() == PRE_ATTACK )
			return;
	}
	// CustomSageEngine (rules 4, E221 12-12, the third cycle's 10'-a COIL-PT-1: DEFERRED 3992; R48T-14, t48t coil 996: the attack on the ground f9818,
	// synced, its PreFire, the shot 9857 (+38 after its request), E3; R50TA-18 the Athena / the Stingray at a point, E3) at a point too: its
	// request a frame before, then its PreAttackDelay (Weapon::ra3WantsPreFireAt / ra3PreFireRequestMaturedAt / preFireWeaponAt; PER_TARGET:
	// another point = another target, R50D-59). CSE_RA3_POINT_PREFIRE_OLD=1: none at a point, as before
	if ( victim == nullptr && pos != nullptr && RA3Weapon::ra3PointPreFireOn() && RA3Weapon::orNone(weapon).ra3WantsPreFireAt( pos, obj ) )
	{
		if ( !RA3Weapon::orNone(weapon).ra3PreFireRequestMaturedAt( obj, pos ) )
			return;
		RA3Weapon::orNone(weapon).preFireWeaponAt( obj, pos );
		RA3Weapon::orNone(weapon).ra3MarkPreFireBySet();	// (E221, PREFIRE_ABORT)
		if ( weapon->getStatus() == PRE_ATTACK )
			return;
	}
	if ( !RA3Weapon::ra3FireMcAfter( obj ) )	// (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: after the shot, below)
		obj->setFiringConditionForCurrentWeapon();
	if ( victim )
		obj->fireCurrentWeapon( victim );
	else
		obj->fireCurrentWeapon( pos );
	// CustomSageEngine (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: R48A-21 79BDE0, E1) the firing model condition after the shot
	if ( RA3Weapon::ra3FireMcAfter( obj ) )
		obj->setFiringConditionForCurrentWeapon();
}

/// 601580 with its argument 1 (92's virtual +0x44, which 7F4650 calls with 1; IDA round 22 A 22.1.7 / change 8,
/// f3e22.c E1): the first weapon of the weapon set's slots (Object+892, +36..+40, each slot's vt+36) that has a target
/// (its +92 not -1: an object or a point), else the current weapon (Id_or892(owner, -1)); with 0, the current one.
/// Ours: the slots in their order; a weapon has a target when it is the current one (the root gives it its point:
/// weaponSetFire) or its turret has an object (getTurretTargetObject). *tur: its turret.
/// CSE_RA3_ATTACK_AIMWEAPON_OLD=1: the current weapon (F3-1's old way 2)
const Weapon *aimWeapon( Object *obj, WhichTurretType *tur )
{
	AIUpdateInterface *ai = obj->getAI();
	const Weapon *current = obj->getCurrentWeapon();
	*tur = ai && current ? ai->getWhichTurretForCurWeapon() : TURRET_INVALID;
	if ( attackAimWeaponOld() || ai == nullptr )
		return current;
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const Weapon *weapon = obj->getWeaponInWeaponSlot( (WeaponSlotType)i );
		if ( weapon == nullptr )
			continue;
		const WhichTurretType t = ai->getWhichTurretForWeaponSlot( (WeaponSlotType)i, nullptr );
		if ( weapon == current || ( t != TURRET_INVALID && ai->getTurretTargetObject( t, FALSE ) != nullptr ) )
		{
			*tur = t;
			return weapon;
		}
	}
	return current;
}

/// CustomSageEngine (rules 4, E235 12-12, the third cycle's P2 TURRET_ARC_AIM: R50-58 / R50C-14) rules 4 and CSE_RA3_TURRET_ARC_AIM_OLD not 1
Bool turretArcAimOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_TURRET_ARC_AIM_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}
/// (E235) CSE_RA3_TURRET_ARC_LOG=1: [ra3arc] lines (prints only)
Bool turretArcLog()
{
	static const Bool on = getenv( "CSE_RA3_TURRET_ARC_LOG" ) != nullptr && getenv( "CSE_RA3_TURRET_ARC_LOG" )[0] == '1';
	return on;
}

/// CustomSageEngine (rules 4, E254 12-14, the fourth cycle's no. 4 ROTATE_AIM: 601580(1) -> 6FB750, the first slot by ID (the slot table sorted by
/// 6DF2D0) whose weapon has a target, R51C-29-1, E2 + E1; every slot has the AI's target, 717480 / 75A070, R51C-29-2) the weapon of the
/// lowest Red Alert 3 slot ID in its weapon set (Object::getRA3SlotIdOf; none given: nullptr)
/// (E267 12-16, AIM_HELD_SLOT: R52TB-3 settles E254-D9: 6FB750 takes the first slot HOLDING a target, not the lowest that has a
/// weapon; a turret that gave its target up, R52TB-2, holds none. This one stays ROTATE_AIM's (no turret asked there); the turrets'
/// case is RA3AIUpdateInterface::ra3HeldSlotTurret, aimTurn below)
static const Weapon *ra3LowestSlotWeapon( const Object *obj )
{
	const Weapon *best = nullptr;
	Int bestId = 0;
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const Weapon *w = obj->getWeaponInWeaponSlot( (WeaponSlotType)i );
		const Int id = RA3WeaponSet::of(obj).getRA3SlotIdOf( (WeaponSlotType)i );
		if ( w != nullptr && id > 0 && ( best == nullptr || id < bestId ) )
		{
			best = w;
			bestId = id;
		}
	}
	return best;
}

/// (6FB750, E1) whether that slot's weapon, a hardpoint's, has what it aims at: it may fire as its owner is, and takes it
static Bool hardpointHolds( Object *obj, const Weapon *weapon, const Coord3D *at, Bool position )
{
	const RA3WeaponTemplate &its = RA3WeaponTemplate::of( weapon->getTemplate() );
	if ( !its.ra3FiringStatusAllows( obj ) )
		return FALSE;
	if ( position )
		return at == nullptr || weaponPointAntiTakes( weapon, at );
	const Object *victim = obj->getAI() != nullptr ? obj->getAI()->getCurrentVictim() : nullptr;
	return victim == nullptr || weaponAntiTakes( weapon, victim );
}
/// (6FB750, E1) the weapon of the first slot, by its number, that has a target, if that is a hardpoint's: the body aims it. A turret's: nullptr, it aims by
/// itself. CSE_RA3_FIRST_HOLDER_OLD=1: the slot of the lowest number alone is looked at
static const Weapon *firstHolderOnBody( Object *obj, const Coord3D *at, Bool position )
{
	const RA3WeaponSet &set = RA3WeaponSet::of( obj );
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const Weapon *best = nullptr;
	Int bestId = 0;
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const WeaponSlotType slot = (WeaponSlotType)i;
		const Weapon *weapon = obj->getWeaponInWeaponSlot( slot );
		const Int id = set.getRA3SlotIdOf( slot );
		if ( weapon == nullptr || id <= 0 || ( bestId != 0 && id >= bestId ) )
			continue;
		Bool holds = FALSE;
		const Bool body = set.isRA3HardpointSlotOf( slot );
		if ( body )
			holds = hardpointHolds( obj, weapon, at, position );
		else if ( ai != nullptr )
			for ( Int t = 0; t < MAX_TURRETS && !holds; ++t )
			{
				const RA3TurretAI *turret = ai->ra3TurretOf( (WhichTurretType)t );
				holds = turret != nullptr && turret->ra3HoldsTarget() &&
					( turret->isRA3SlotTurret() ? (Int)turret->getRA3SlotTurretId() == id : turret->isWeaponSlotOnTurret( slot ) );
			}
		if ( holds )
		{
			bestId = id;
			best = body ? weapon : nullptr;
		}
	}
	return best;
}
/// CustomSageEngine (rules 4, E254 12-14, SLOT_BODY_AIM: 601580(1), R51C-29-1, E2 + E1) the lowest Red Alert 3 slot's weapon when that slot is a
/// hardpoint's and its weapon not the current one (the Twinblade's rockets, its slot 1, beside its turret's chaingun); else nullptr
static const Weapon *ra3LowestHardpointWeapon( Object *obj, const Coord3D *at = nullptr, Bool position = FALSE )
{
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_FIRST_HOLDER_OLD") ) )
		return firstHolderOnBody( obj, at, position );
	Int best = -1, bestId = 0;
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const Int id = RA3WeaponSet::of(obj).getRA3SlotIdOf( (WeaponSlotType)i );
		if ( obj->getWeaponInWeaponSlot( (WeaponSlotType)i ) != nullptr && id > 0 && ( best < 0 || id < bestId ) )
		{
			best = i;
			bestId = id;
		}
	}
	if ( best < 0 || !RA3WeaponSet::of(obj).isRA3HardpointSlotOf( (WeaponSlotType)best ) )
		return nullptr;
	const Weapon *bw = obj->getWeaponInWeaponSlot( (WeaponSlotType)best );
	const char *slotOrderOld = CSE_LOGIC_ENV("CSE_RA3_SLOT_ID_ORDER_OLD");
	const Bool slotOrderNew = RA3Pathfinder::ra3Rules4Game() && !(slotOrderOld != nullptr && slotOrderOld[0] == '1');
	if ( !slotOrderNew )
		return bw == obj->getCurrentWeapon() ? nullptr : bw;
	if ( !RA3WeaponTemplate::of(bw->getTemplate()).ra3FiringStatusAllows( obj ) )
		return nullptr;
	if ( position && at != nullptr )
	{
		const Int pMask = (TheTerrainLogic && TheTerrainLogic->isUnderwater(at->x, at->y)) ? WEAPON_ANTI_WATER : WEAPON_ANTI_LAND;
		if ( (RA3WeaponTemplate::of(bw->getTemplate()).getForbiddenAntiMask() & pMask) != 0 || (bw->getAntiMask() & (pMask | WEAPON_ANTI_GROUND)) == 0 )
			return nullptr;
	}
	else if ( const AIUpdateInterface *ai = obj->getAI() )
	{
		if ( const Object *vic = ai->getCurrentVictim() )
			if ( !RA3WeaponSet::antiMaskTakes( bw->getAntiMask(), vic, RA3WeaponTemplate::of(bw->getTemplate()).getForbiddenAntiMask() ) )
				return nullptr;
	}
	return bw;
}

/** 7F4650 (E1, E2), HELD_BY_RECORD. The weapon is 601580(1)'s: that of the first slot with a target (6FB750), else the one in hand (6FB720). It is on a turret, and the
	unit's chooser does not say RotateToTargetWhenAiming (6D93A0): the turret's record says whether it takes that place (80E2B0: none of its
	InvalidIdleScanObjectStatus on, and in its arc, 7F2940); if so the hull stays, and a turn under way is over (AI+548 == 3: vt+624). Else, and for a hardpoint's
	(its unit's record never takes it: C58C44's third, 7A8B80), the hull turns by that weapon: its AimDirection (+32) off the place, to within its
	AcceptableAimDelta (+28), 0.035 at least */
static Bool aimTurnBySlot( Object *obj, RA3AIUpdateInterface *ai, const Coord3D *at, Real *tolerance, Real *turnBy )
{
	WeaponSlotType slot = PRIMARY_WEAPON;
	WhichTurretType turret = TURRET_INVALID;
	const Weapon *weapon = nullptr;
	if ( ai->ra3FirstSlotWithTarget( slot, turret ) )
		weapon = obj->getWeaponInWeaponSlot( slot );
	else if ( ( weapon = obj->getCurrentWeapon( &slot ) ) != nullptr )
		turret = ai->ra3TurretOfSlot( slot );
	*turnBy = ThePartitionManager->getRelativeAngle2D( obj, at );
	if ( turret != TURRET_INVALID && !ai->ra3RotateToTargetOn() && !ai->isTurretRA3Busy( turret ) &&
		( ai->isTurretRA3InArc( turret, *turnBy ) || !ai->ra3TurretForcesBodyRotate( turret ) ) )	// (the last: Uprising's own field)
	{
		if ( ai->isLocomotorGoalAngle() )
			ai->setLocomotorGoalNone();
		*tolerance = 0.0f;
		*turnBy = 0.0f;
		return false;
	}
	*tolerance = std::max( weapon != nullptr ? weapon->getAimDelta() : 0.0f, 0.035f );
	const Real aside = weapon != nullptr && stateOf112( CSE_LOGIC_ENV("CSE_RA3_AIM_DIRECTION_OLD") ) ?
		RA3WeaponTemplate::of( weapon->getTemplate() ).getRA3AimAside() : 0.0f;
	if ( aside > 0.0f )
		*turnBy = normalizeAngle( *turnBy - aside );
	return fabs( *turnBy ) > *tolerance;
}

/// (before HELD_BY_RECORD: aimTurnBySlot)
/// 7F4650 (atk20.c, E1): does the body still turn to aim at `at` (true), with the angle d it has left (*turnBy) and the
/// tolerance (*tolerance). The weapon's turret takes the aim when it can (6F7D10's turret, its virtual +8 with the
/// point): the body not; a locomotor goal that is an angle (AI+548 == 3) goes (vt+624). Else the tolerance is the
/// weapon template's +28 (ours: AimDelta), at least 0.035, and d the angle to the point from the facing (Vec_angleFrom;
/// less the template's +32 when above 0: not ours). Ours: a turret takes it when it turns (getTurretTurnRate);
/// 6D93A0 (the AI's test before the turret's) not known. F3-3: in 92 (position) the weapon and its turret are 601580's
/// (aimWeapon)
Bool aimTurn( State *state, const Coord3D *at, Real *tolerance, Real *turnBy, Bool position = FALSE )
{
	Object *obj = state->getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if ( RA3AIUpdateInterface *its = RA3AIUpdateInterface::ra3SlotsByTargetOn() && !attackAimWeaponOld() ? RA3AIUpdateInterface::of( obj ) : nullptr )
		return aimTurnBySlot( obj, its, at, tolerance, turnBy );
	WhichTurretType tur = TURRET_INVALID;
	const Weapon *weapon = position ? aimWeapon( obj, &tur ) : obj->getCurrentWeapon();
	if ( weapon && ai )
	{
		if ( !position )
			tur = ai->getWhichTurretForCurWeapon();
		// CustomSageEngine (rules 4, E254 12-14, the fourth cycle's no. 4 ROTATE_AIM: R51-29 = R51C-29-5 / R46B-12, 7F4681 call 6D93A0 / jne: the AI's
		// RotateToTargetWhenAiming (+0x1E) true skips the turret, E2; the tolerance v5's, 601580(1), E2 + E1) no turret takes the aim: the body
		// turns to within the lowest slot's weapon's AcceptableAimDelta, at least 0.035 (below; the Riptide's chaingun, 0d: its hull faces the
		// target, its torpedo launcher's 20 / 20 then holds it). CSE_RA3_ROTATE_AIM_OLD=1: as before (RA3AIUpdateInterface::ra3RotateToTargetOn)
		if ( RA3AIUpdateInterface::fromAI(ai)->ra3RotateToTargetOn() )
		{
			tur = TURRET_INVALID;
			if ( const Weapon *first = ra3LowestSlotWeapon( obj ) )
				weapon = first;
		}
		// CustomSageEngine (rules 4, E254 12-14, SLOT_BODY_AIM: 7F4650 asks 601580(1)'s weapon, the lowest slot ID's, R51C-29-1, E2 + E1; e254rk1's air_attack:
		// the Twinblade's rockets held by the body's gate while its chaingun's turret took the aim) the lowest slot a hardpoint's: its weapon's
		// tolerance, the body turns (its gate the body's, 712EE0). CSE_RA3_SLOT_BODY_AIM_OLD=1: as before
		else if ( (!position || !(CSE_LOGIC_ENV("CSE_RA3_SLOT_ID_ORDER_OLD") && CSE_LOGIC_ENV("CSE_RA3_SLOT_ID_ORDER_OLD")[0] == '1')) &&
		          RA3AIUpdateInterface::ra3SlotBodyAimOn() )
		{
			if ( const Weapon *first = ra3LowestHardpointWeapon( obj, at, position ) )
			{
				tur = TURRET_INVALID;
				weapon = first;
			}
		}
		// CustomSageEngine (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": AIM_HELD_SLOT, R52TB-3: 7F4650 asks 601580(1) ->
		// 6FB750, the first slot in slot order that holds a target, else the current weapon, E2 + E3 t52b: the Shogun firing astern,
		// its hull still) an object with a slot turret: that slot's turret and weapon are asked below (its arc, its turn rate, busy);
		// none holds one: the current weapon's, as before. Not for ROTATE_AIM's objects nor where SLOT_BODY_AIM gave the body the
		// aim. CSE_RA3_AIM_HELD_SLOT_OLD=1: as before
		const char *multiPosOld = CSE_LOGIC_ENV("CSE_RA3_MULTI_TURRET_POS_OLD");
		const Bool allowHeldPos = !(multiPosOld != nullptr && multiPosOld[0] == '1');
		if ( (!position || allowHeldPos) && !RA3AIUpdateInterface::fromAI(ai)->ra3RotateToTargetOn() &&
		     !( RA3AIUpdateInterface::ra3SlotBodyAimOn() && ra3LowestHardpointWeapon( obj, at, position ) != nullptr ) )
		{
			WeaponSlotType ra3HeldSlot = PRIMARY_WEAPON;
			const WhichTurretType ra3Held = RA3AIUpdateInterface::fromAI(ai)->ra3HeldSlotTurret( &ra3HeldSlot );
			if ( ra3Held != TURRET_INVALID )
			{
				tur = ra3Held;
				if ( const Weapon *held = obj->getWeaponInWeaponSlot( ra3HeldSlot ) )
					weapon = held;
			}
		}
		// (rules 4, r26 D S-6) a busy turret (TurretAI::isRA3Busy) does not take the aim: the body turns (the turret's 9
		// waits for the body within 0.1 rad: 7EE380). Settled (r28 B 28.5.1, E1 + E2): 7F4650 does not look at the turret's
		// machine; 6F7D10's slot gives the turret's target record (81C600), whose vt+8 (C5A2B8[2] = 80E2B0) is true with no
		// turret, false while the owner has a status of the turret's InvalidIdleScanObjectStatus (the busy test 7FF2F0's
		// mask), else 7F2940's arc test: a busy turret does not take the aim, the body turns. The arc test (the body-relative
		// angle less NaturalTurretAngle within the turret's MaxDeflection) was not done (the default 180 / 180 always takes it).
		// CustomSageEngine (rules 4, E235 12-12, the third cycle's P2 TURRET_ARC_AIM: R50-58 / R50C-14, the playtest's item 46; 7F2940 tu28.c E1,
		// the data's +0x44 / +0x48 / +0x4C E2) now done: the target's angle from the body's facing less the turret's NaturalTurretAngle,
		// folded to (-pi, pi], strictly inside (-MaxDeflectionClockwise, MaxDeflectionAntiClockwise) (TurretAI::isRA3InArc), else the
		// body turns (below); asked each frame, so the turret takes it back the frame the target is inside its arc (the Riptide's
		// torpedo launcher, 20 / 20: a ship abeam turns the hull to within 20 degrees). Only a turret with a MaxDeflection (the
		// default 180 / 180 differs only for a target exactly behind). CSE_RA3_TURRET_ARC_AIM_OLD=1 (and rules 2 / 3):
		// not done, as before
		const Real ra3ArcAngle = tur != TURRET_INVALID && turretArcAimOn() ? ThePartitionManager->getRelativeAngle2D( obj, at ) : 0.0f;
		const Bool ra3OutOfArc = tur != TURRET_INVALID && turretArcAimOn() && RA3AIUpdateInterface::fromAI(ai)->ra3TurretForcesBodyRotate( tur ) && !RA3AIUpdateInterface::fromAI(ai)->isTurretRA3InArc( tur, ra3ArcAngle );
		if ( ra3OutOfArc && turretArcLog() )
			fprintf( stderr, "[ra3arc] frame %u %s %u turret %d: the target %.2f deg off its facing (%.2f), out of its arc: the body turns\n",
				TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)tur, ra3ArcAngle * 180.0f / PI,
				obj->getOrientation() * 180.0f / PI );
		if ( tur != TURRET_INVALID && ai->getTurretTurnRate( tur ) != 0.0f && !RA3AIUpdateInterface::fromAI(ai)->isTurretRA3Busy( tur ) && !ra3OutOfArc )
		{
			// (E235: the turret takes it again after the body turned for the arc; prints only)
			if ( turretArcLog() && tur != TURRET_INVALID && ai->isLocomotorGoalAngle() && turretArcAimOn() )
				fprintf( stderr, "[ra3arc] frame %u %s %u turret %d: in its arc again (%.2f deg off its facing %.2f): the turret takes it\n",
					TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)tur, ra3ArcAngle * 180.0f / PI,
					obj->getOrientation() * 180.0f / PI );
			if ( ai->isLocomotorGoalAngle() )
				ai->setLocomotorGoalNone();
			*tolerance = 0.0f;
			*turnBy = 0.0f;
			return false;
		}
	}
	*tolerance = weapon ? weapon->getAimDelta() : 0.0f;
	if ( *tolerance < 0.035f )
		*tolerance = 0.035f;
	*turnBy = ThePartitionManager->getRelativeAngle2D( obj, at );
	return fabs( *turnBy ) > *tolerance;
}

/// 7F4780 (E1): the turn. With a locomotor (AI+540): the locomotor's goal the facing plus d (vt+620,
/// setLocomotorGoalOrientation) while the tolerance is under pi and d over it, and it can stand still: one that has a least speed (75CC10,
/// MinSpeed) is not turned, it flies on as it was told. CSE_RA3_AIM_LEAST_SPEED_OLD=1: turned too, as before.
/// Not here: the CHANGING_FIRINGARC set (15) while d is over half the template's FiringArc (+288, under 360) and the object's +612: no object of
/// Red Alert 3's has a FiringArc
void aimStep( Object *obj, Real tolerance, Real turnBy )
{
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr || !ai->hasCurLocomotor() )
		return;
	const RA3AIUpdateInterface *its = RA3AIUpdateInterface::fromAI( ai );
	if ( its != nullptr && its->getRA3CurLocomotor() != nullptr && its->getRA3CurLocomotor()->ra3HasLeastSpeed() &&
		stateOf112( CSE_LOGIC_ENV("CSE_RA3_AIM_LEAST_SPEED_OLD") ) )
		return;
	if ( tolerance < PI && fabs( turnBy ) > tolerance )
		ai->setLocomotorGoalOrientation( obj->getOrientation() + turnBy );
}

/// 7FDD10 with the argument 157 (8036B0's 37 and 86 -> 84): IDA round 21 A item 9 (E1): it first says no when the goal
/// object is nearer than the weapon's minimum range less 5 (6FEA10; F3-2, round 22 A 22.1.8, E1): the goal point stays
/// while the target is too near. F3-3 (IDA round 22 A 22.1.3 / change 7, f3e22.c E1): then 7FDC60(state, 157): no goal
/// object, or one that is IMMOBILE (KindOf 4), -> no; the target's 2D distance from the machine's recorded point
/// (+56 / +60: written by 84's 7EF210, round 21 A; ours the machine's goal point, which 1's enter and 84 set) squared
/// at most 0.16 times its squared distance from the owner (40 %) -> no; else status 157 (RESET_GOAL_POSITION) on and
/// yes (-> 84). 157 is only set here; 1's cleanup (803920 / 7F6D30) takes it off. CSE_RA3_ATTACK_MOVED_OLD=1: status
/// 157 tested and taken off (F3-1: nothing in ours sets it for a unit that attacks, only the miners' 2010)
/// GOAL_RECORD (E1 + E2): the machine keeps the target's place itself (+56: 7F6B40 and 7EF210 write it, 7FDC60 reads it; ours the child machine's offset, which
/// 8036B0 has no other use for), and not the one 83 picked beside it (+44); and 84 is over as it begins (7EF210: -1), so the new way is asked for in the
/// same frame. CSE_RA3_GOAL_RECORD_OLD=1: the machine's point, and 84 a frame long
static Bool goalRecordOn() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_GOAL_RECORD_OLD") ); }
static void recordGoal( SageChildMachine *machine, const Coord3D &place )
{
	Coord2D at;
	at.x = place.x;
	at.y = place.y;
	if ( machine != nullptr && goalRecordOn() )
		machine->setOffset( at );
}
Bool resetGoalTaken( State *state, Int arg )
{
	Object *obj = state->getMachineOwner();
	const Object *target = goalOf( state );
	if ( insideMinimumRange( firstInUse( obj ), obj, target ) )
		return false;
	if ( !attackMovedOld() )
	{
		if ( target == nullptr || target->isKindOf( KINDOF_IMMOBILE ) )
			return false;
		const Coord3D *t = target->getPosition();
		const Coord3D *at = SageStateKernel::point( *state->getMachine() );
		const Coord3D *o = obj->getPosition();
		const Coord2D kept = childOf( state )->getOffset();
		const Real mx = t->x - ( goalRecordOn() ? kept.x : at->x ), ox = t->x - o->x, my = t->y - ( goalRecordOn() ? kept.y : at->y ), oy = t->y - o->y;
		if ( mx * mx + my * my <= ox * ox * 0.16f + oy * oy * 0.16f )
			return false;
		RA3WeaponStatuses::set( obj, "RESET_GOAL_POSITION", TRUE );
		return true;
	}
	static const Int resetGoal = ra3Status( "RESET_GOAL_POSITION" );
	if ( resetGoal < 0 || !RA3WeaponStatuses::isOn( obj, resetGoal ) )
		return false;
	RA3WeaponStatuses::set( obj, "RESET_GOAL_POSITION", FALSE );
	return true;
}

/// CustomSageEngine (rules 4, E152 12-05, package 8A, the units' own view: claude_docs/aicombat_los_1205.md; r43_result_C-cont 8, AIM-2b;
/// r32_results_A R32-01, r32_results_A_p2 R32-04) the package's switches (each unset: the original's way, under rules 4 only). The cell
/// test stays wallCellBlocks (697930's rewrite put off until round 47's Q12: debris_t22g2, calibrated on the original's t22g-2 trace,
/// has the original write a non-wall building as the blocker, against r32's E1 reading of its step 8).
/// (AIM-2b; 69FED0 / 7F7990 / 7F7810, E1 + E2) the units' own view tests read the weapon's ATTACK_NEEDS_LINE_OF_SIGHT by its bit
/// (isRA3LineOfSightFlag, E89's import; before: isRA3AttackNeedsLineOfSight, never set) (CSE_RA3_UNIT_LOS_OLD)
Bool unitLosNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_UNIT_LOS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}
/// (R32-01 (2): 719D10 / 6FECA0 / 5BA910, E1 + E2) the terrain view's two ends as the original's (CSE_RA3_UNIT_LOS_TERRAIN_OLD)
Bool losTerrainNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_UNIT_LOS_TERRAIN_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// (E152) CSE_DIAG_LOS (prints only, not a logic switch): each blocked view of a unit's own test (not the micromanager's) to stderr:
/// the frame, the owner, the target, where from, what blocked it (the terrain, or the cell's object and the blocker written)
Bool losDiag()
{
	static const Bool on = getenv( "CSE_DIAG_LOS" ) != nullptr;
	return on;
}

/// (E152) a Red Alert 3 KindOf by its name: the template's RA3KindOf (the game's bit) when it has them, else the engine's KindOf of
/// that name (none of that name: not one)
struct LosKind
{
	Int ra3, engine;
	explicit LosKind( const char *name ) : ra3( RA3GameObjectTemplate::kindOfBit( name ) ), engine( KindOfMaskType::getSingleBitFromName( name ) ) { }
	Bool of( const Object *o ) const
	{
		const ThingTemplate *t = o->getTemplate();
		if ( RA3GameObjectTemplate::of(t).hasKindOf() )
			return ra3 >= 0 && RA3GameObjectTemplate::of(t).hasKindOfBit( ra3 );
		return engine >= 0 && t->isKindOf( (KindOfType)engine );
	}
};

/// (E152, R32-01 (1): 985C70, E1 + E2) how far the highest point of its geometry is above its position: the largest over its
/// shapes of (a SPHERE's major radius, else its height) + its offset's z, at least 0 (the object's geometry as it was made)
Real losGeomTop( const Object *o )
{
	const GeometryInfo &g = o->getGeometryInfo();
	Real top = 0.0f;
	if ( const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g) )
	{
		for ( const RA3GeometryShape &s : *shapes )
		{
			const Real h = ( s.type == GEOMETRY_SPHERE ? s.majorRadius : s.height ) + s.z;
			if ( h > top )
				top = h;
		}
		return top;
	}
	const Real h = g.getMaxHeightAbovePosition();
	return h > top ? h : top;
}

/// (E152, R32-01 (2) 719D10 / 6FECA0, (5) 5BA910, E1 + E2; CSE_RA3_UNIT_LOS_TERRAIN_OLD) the terrain's view from the given place
/// with the owner's top (a SUBMARINE's not raised) to the target's own position with its top (not its centre; a SUBMARINE's not
/// raised), or to the place as given; the lower x (then y) end first. The walk is 5C63F0's and
/// 8E6F60's (RA3PartitionManager::isClearOver). Not here: 697EE0 (a wall-top's end; no object of the
/// data is WALK_ON_TOP_OF_WALL). 697F20: the end of one that is a BRIDGE or a BRIDGE_SEGMENT itself
Bool losTerrainClear( const Object *obj, const Coord3D &from, const Object *target, const Coord3D &to )
{
	static const LosKind submarine( "SUBMARINE" ), bridge( "BRIDGE" ), segment( "BRIDGE_SEGMENT" );
	Coord3D a = from;
	Coord3D b = target ? *target->getPosition() : to;
	if ( !submarine.of( obj ) )
		a.z += losGeomTop( obj );
	if ( target && !submarine.of( target ) )
		b.z += losGeomTop( target );
	if ( target && ( bridge.of( target ) || segment.of( target ) ) && b.x >= 0.0f && b.y >= 0.0f &&
		RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_BRIDGE_VIEW_END_OLD") ) )
	{
		b.x = (Int)( b.x * 0.05f ) * 20.0f + 10.0f;
		b.y = (Int)( b.y * 0.05f ) * 20.0f + 10.0f;
		b.z = a.z;
	}
	const Bool aFirst = b.x > a.x || ( a.x == b.x && b.y > a.y );
	return ThePartitionManager->isClearLineOfSightTerrain( nullptr, aFirst ? a : b, nullptr, aFirst ? b : a );
}
/// 69FED0's walk (F3-3, the wall), for 813540's 7F78D0
Bool attackViewBlocker( Object *obj, const Coord3D &from, const Object *target, const Coord3D &to, ObjectID *blocker,
	 Bool aiMicro = false );	// (E89: aiMicro, the skirmish AI micromanager's test)

/// 7F5090's context of 82B560 / 82B7D0 (IDA round 22 A 22.1.6, f3e22.c E1): the owner, the goal object and the point T
/// (the goal object's place, else the machine's point), the current weapon (none: no spot), the AI's surfaces (AI+528:
/// ours the locomotor set's), the owner's cell radius and centring (6882A0: Generals' getRadiusAndCenter, with the
/// template's +272: ours radiusAndCenterOf), the walk's stop (+49) and the cell found (+16..+24). Not ours: +36 / +37 /
/// +40 / +44 (the template's +589 / +268, 6DD470, AI+533)
struct AttackSpotSearch
{
	Object *obj;
	const Object *target;
	Coord3D at;
	const Weapon *weapon;
	LocomotorSurfaceTypeMask surfaces;
	Int radius;
	Bool center;
	Bool stopped;
	Coord3D found;
	Bool g20;			///< (P-B PF-08, SPOT20) on the 20-unit cells (spot20On)
	Int L;				///< (the same) the owner's layer of the 20-unit cells: 1 the ground, a bridge's 2..15 (the layers built)
};
Bool initAttackSpot( AttackSpotSearch &s, Object *obj, const Object *target, const Coord3D &point )
{
	const AIUpdateInterface *ai = obj->getAI();
	s.obj = obj;
	s.target = target;
	s.at = target ? *target->getPosition() : point;
	s.weapon = firstInUse( obj );
	s.surfaces = ai ? ai->getLocomotorSetValidSurfaces() : 0;
	s.radius = 0;
	s.center = FALSE;
	TheAI->pathfinder()->radiusAndCenterOf( obj, s.radius, s.center );
	s.stopped = FALSE;
	s.found.zero();
	s.g20 = spot20On();
	s.L = s.g20 && obj->getLayer() != LAYER_GROUND && RA3Pathfinder::get()->ra3G20LayersBuilt() ? (Int)obj->getLayer() : 1;
	return s.weapon != nullptr && ai != nullptr;
}

/// Point_times20 (f3e22.c E1): a cell's place, its centre or (not centred) 0.05 of a cell in (as Generals'
/// adjustCoordToCell), at the layer's height; on the ground a water cell (type 1 or 7: ours CELL_WATER) at the water's
/// surface when that is above (Sample_below15: ours TerrainLogic::isUnderwater)
Coord3D cellSpot( Int x, Int y, Bool center, PathfindLayerEnum layer )
{
	const Real f = center ? 0.5f : 0.05f;
	Coord3D p;
	p.x = ( (Real)x + f ) * PATHFIND_CELL_SIZE_F;
	p.y = ( (Real)y + f ) * PATHFIND_CELL_SIZE_F;
	p.z = TheTerrainLogic->getLayerHeight( p.x, p.y, layer );
	if ( layer == LAYER_GROUND )
	{
		const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, x, y );
		Real water = 0.0f;
		if ( cell && cell->getType() == PathfindCell::CELL_WATER && TheTerrainLogic->isUnderwater( p.x, p.y, &water )
			&& water > p.z )
			p.z = water;
	}
	return p;
}

/// 804620's first half (6F7E20): the weapon's range from that place, Weapon::isGoalPosWithinAttackRange for an object, pointInRange for a point
static Bool spotInOwnReach( const AttackSpotSearch &s, const Coord3D &from )
{
	if ( everySlotAsked() )
		return anySlotReaches( s.obj, nullptr, from, s.target, &s.at );
	// (f3d, IDA round 23 B 23.3.4, E1) 804620 goes through Slot_match52 -> 7421B0 too: the anti-mask test (7138F0)
	// first, for an object (CSE_RA3_ATTACK_ANTIMASK_OLD=1: not asked)
	if ( s.target && !weaponAntiTakes( s.weapon, s.target ) )
		return otherSlotReaches( s.obj, s.weapon, s.target, &from );
	// (f3d, IDA round 23 B 23.3.3) 804620 -> 7421B0 -> 725950's object branch from the cell's place
	if ( s.target )
		return objectInRange( s.weapon, s.obj, &from, s.target );
	if ( !weaponPointAntiTakes( s.weapon, &s.at ) )
		return false;
	return pointInRange( s.weapon, s.obj, &from, &s.at );
}

/// 804620 (813540, E1): it can attack from there, and so can its riders
Bool spotInReach( const AttackSpotSearch &s, const Coord3D &from )
{
	return spotInOwnReach( s, from ) && ridersReach( s.obj, from, s.target, &s.at );
}

/// CustomSageEngine (rules 4, E152 12-05, package 8A; r32_results_A_p3 (7), 7F7810 before 7F78D0's 69FED0, E2; CSE_RA3_UNIT_LOS_OLD) the view
/// from the spot: a MeleeWeapon or ContactWeapon with the flag (its bit), the owner's height (where it is now) less than 20 from
/// the target's place's -> clear; else attackViewBlocker from the spot. =1: attackViewBlocker only, as before
Bool spotViewBlocked( AttackSpotSearch &s, const Coord3D &at, ObjectID *blocker )
{
	if ( unitLosNew() && s.weapon != nullptr && RA3WeaponTemplate::of(s.weapon->getTemplate()).isRA3LineOfSightFlag()
		&& ( RA3WeaponTemplate::of(s.weapon->getTemplate()).isRA3MeleeWeapon() || RA3WeaponTemplate::of(s.weapon->getTemplate()).isRA3ContactWeapon() )
		&& fabs( s.obj->getPosition()->z - s.at.z ) < 20.0f )
	{
		*blocker = INVALID_ID;
		return false;
	}
	Coord3D over = s.at;		// (7F78D0: 10 over it)
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_SPOT_POINT_VIEW_OLD") ) )
		over.z += 10.0f;
	return attackViewBlocker( s.obj, at, s.target, over, blocker );
}

/// (813540 -> 6D9430, E1) too high over the cell to shoot from it: not asked of one that keeps a place in the air (a hovering Twinblade
/// attacks from where it is). CSE_RA3_SPOT_AIR_OLD=1: asked of all, as before
Bool tooHighOver( const Object *obj, const Coord3D &at )
{
	if ( obj->getPosition()->z - at.z <= 10.0f )
		return false;
	const AIUpdateInterface *ai = obj->getAI();
	return !( ai != nullptr && ai->isAircraftThatAdjustsDestination() && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SPOT_AIR_OLD") ) );
}

/// (P-B PF-08, SPOT20) 813540 on the 20-unit cells: none there (off the map) -> no; not passable or the footprint not fitting
/// (RA3Pathfinder::ra3Spot20Fits) or the owner more than 10 above the cell's place -> no, and the walk stops (+49); else yes when
/// the weapon reaches T from the place (spotInReach) and the view is clear (attackViewBlocker), the place kept
Bool spotCell20( AttackSpotSearch &s, Int X, Int Y )
{
	RA3Pathfinder *pathfinder = RA3Pathfinder::get();
	if ( pathfinder->ra3Cell( X, Y ) == nullptr )
		return false;
	const Coord3D at = pathfinder->ra3Spot20Point( s.obj, X, Y, s.L );
	if ( !pathfinder->ra3Spot20Fits( s.obj, X, Y, s.L ) || tooHighOver( s.obj, at ) )
	{
		s.stopped = TRUE;
		return false;
	}
	ObjectID blocker = INVALID_ID;
	if ( !spotInReach( s, at ) || spotViewBlocked( s, at, &blocker ) )
		return false;
	s.found = at;
	return true;
}

/// 813540 (IDA round 22 A 22.1.6, f3e22.c E1): one cell, on the owner's layer (Cell_atOrAlt: a bridge's cell, else the
/// ground's). None there: no. Not passable for the AI's surfaces (Cell_gateIsZero: ours validMovementPosition, not a
/// crusher), the owner not fitting (SpatialQuery_Process: ours Pathfinder::checkDestination, ra3CellFits), or the
/// owner more than 10 above the cell's place (unless it keeps a place in the air: tooHighOver) -> no, and the walk
/// stops (+49). Else yes when the weapon reaches T from the cell's place (804620: spotInReach) and the view is clear
/// (7F78D0, 69FED0: attackViewBlocker from there), the place kept
Bool spotCell( AttackSpotSearch &s, Int x, Int y )
{
	if ( s.g20 )
		return spotCell20( s, x, y );	// (P-B PF-08, SPOT20)
	RA3Pathfinder *pathfinder = RA3Pathfinder::get();
	const PathfindLayerEnum layer = s.obj->getLayer();
	PathfindCell *cell = pathfinder->getCell( layer, x, y );
	if ( cell == nullptr )
		return false;
	const Coord3D at = cellSpot( x, y, s.center, layer );
	if ( !pathfinder->validMovementPosition( FALSE, s.surfaces, cell )
		|| !pathfinder->ra3CellFits( s.obj, x, y, layer, s.radius, s.center )
		|| tooHighOver( s.obj, at ) )
	{
		s.stopped = TRUE;
		return false;
	}
	ObjectID blocker = INVALID_ID;
	if ( !spotInReach( s, at ) || spotViewBlocked( s, at, &blocker ) )
		return false;
	s.found = at;
	return true;
}

/// 829BA0 -> 826C20 (f3e22.c E1): the cells on the line from one place to another (each 0.05 of its x / y, truncated:
/// CB11F4), Bresenham's way, while they are on the map (Cell_atOrAlt on the ground layer); the first that 813540 takes
/// wins; none after the walk has stopped. Ours (F3-3b fix, 2026-11-06): our cells (1 / PATHFIND_CELL_SIZE_F, 0.1; the
/// original's 0.05 is its cells of 20), as cellSpot, the grid and the footprint test read them
Bool spotOnLine( AttackSpotSearch &s, const Coord3D &from, const Coord3D &to )
{
	// (P-B PF-08, SPOT20) the original's cells of 20 (0.05, CB11F4's truncation)
	const Real k = s.g20 ? 0.05f : 1.0f / PATHFIND_CELL_SIZE_F;
	Int x = (Int)( from.x * k ), y = (Int)( from.y * k );
	const Int x1 = (Int)( to.x * k ), y1 = (Int)( to.y * k );
	const Int dx = abs( x1 - x ), dy = abs( y1 - y );
	Int n, e, straight, diagonal, sx, sy;
	if ( dx < dy )
	{
		n = dy + 1;
		straight = 2 * dx;
		e = 2 * dx - dy;
		diagonal = 2 * ( dx - dy );
		sx = 0;
		sy = 1;
	}
	else
	{
		n = dx + 1;
		straight = 2 * dy;
		e = 2 * dy - dx;
		diagonal = 2 * ( dy - dx );
		sx = 1;
		sy = 0;
	}
	Int dxs = 1, dys = 1;
	if ( x > x1 )
	{
		sx = -sx;
		dxs = -1;
	}
	if ( y > y1 )
	{
		sy = -sy;
		dys = -1;
	}
	RA3Pathfinder *pathfinder = RA3Pathfinder::get();
	for ( Int i = 0; i < n && ( s.g20 ? pathfinder->ra3Cell( x, y ) != nullptr : pathfinder->getCell( LAYER_GROUND, x, y ) != nullptr ); ++i )
	{
		if ( !s.stopped && spotCell( s, x, y ) )
			return true;
		if ( e >= 0 )
		{
			e += diagonal;
			x += dxs;
			y += dys;
		}
		else
		{
			e += straight;
			x += sx;
			y += sy;
		}
	}
	return false;
}

/// 82B560 UnitAI_attackPath_buildPathA (IDA round 22 A 22.1.6, f3e22.c E1): the unit line from the owner O to T (+x
/// when they are at one place); the cells from O to O + 300 times it (spotOnLine); none, and the weapon's minimum range
/// less 5 (6DED20) above 0: those from O to O - 300 times it (backing off), the stop cleared first
Bool spotAlongLine( Object *obj, const Object *target, const Coord3D &point, Coord3D *spot )
{
	AttackSpotSearch s;
	if ( !initAttackSpot( s, obj, target, point ) )
		return false;
	const Coord3D o = *obj->getPosition();
	Real ux = s.at.x - o.x, uy = s.at.y - o.y, uz = s.at.z - o.z;
	const Real lengthSqr = uz * uz + uy * uy + ux * ux;
	if ( lengthSqr >= 0.0001f )
	{
		const Real inv = 1.0f / sqrtf( lengthSqr );
		ux *= inv;
		uy *= inv;
		uz *= inv;
	}
	else
	{
		ux = 1.0f;
		uy = 0.0f;
		uz = 0.0f;
	}
	Coord3D end;
	end.x = ux * 300.0f + o.x;
	end.y = uy * 300.0f + o.y;
	end.z = uz * 300.0f + o.z;
	if ( !spotOnLine( s, o, end ) )
	{
		if ( RA3WeaponTemplate::of(s.weapon->getTemplate()).getRA3MinimumAttackRange() <= 0.0f )
			return false;
		end.x = o.x - ux * 300.0f;
		end.y = o.y - uy * 300.0f;
		end.z = o.z - uz * 300.0f;
		s.stopped = FALSE;
		if ( !spotOnLine( s, o, end ) )
			return false;
	}
	*spot = s.found;
	return true;
}

/// the cells 82B7D0 may look at: [CE3E2C+24] (82B883, E2), PathfindSettings' MaxCellsAdjustTargetDestination, 400 in both games' data.
/// CSE_RA3_SPOT_RINGS_OLD=1 and our cells of 10: 900 of the original's, 3600 of ours, as before it was known
const Int ATTACK_SPOT_RING_CELLS = 3600;
static Int spotRingCells()
{
	return stateOf112( CSE_LOGIC_ENV("CSE_RA3_SPOT_RINGS_OLD") ) ? SagePathfindSettings::get().m_maxCellsAdjustTargetDestination : ATTACK_SPOT_RING_CELLS / 4;
}

/// 826A10 (f3e22.c E1): rings of cells round a centre, from the offset (x, y) with the side `side`: each ring the four
/// sides (side, side, side + 1, side + 1 cells), the budget less 4 x side + 2; in the first ring with cells 813540
/// takes, the one with the least squared offset (an offset of 0 counts as none); else the side 2 more, while the
/// budget lasts
Bool spotRings( AttackSpotSearch &s, Int cx, Int cy, Int budget, Int side, Int x, Int y, Int *outX, Int *outY )
{
	Int best = 0;
	if ( budget <= 0 )
		return false;
	Int n = side, ring = 4 * side;
	for ( ;; )
	{
		budget += -2 - ring;
		for ( Int k = 0; k < 4; ++k )
		{
			for ( Int left = k < 2 ? n : n + 1; left > 0; --left )
			{
				if ( k == 0 )
					++x;
				else if ( k == 1 )
					++y;
				else if ( k == 2 )
					--x;
				else
					--y;
				const Int d = y * y + x * x;
				if ( ( best == 0 || d < best ) && spotCell( s, x + cx, y + cy ) )
				{
					best = d;
					*outX = x + cx;
					*outY = y + cy;
				}
			}
		}
		if ( best != 0 )
			return true;
		ring += 8;
		n += 2;
		if ( budget <= 0 )
			return false;
	}
}

/// 82B7D0 UnitAI_attackPath_buildPathB (IDA round 22 A 22.1.6, f3e22.c E1): rings round the owner's cell (its place
/// times 0.05, rounded), the first at r = 0.05 x (the minimum range less 5) cells (6DED20; the side 2r + 1, the budget
/// [CE3E2C+24] + (r - 1)^2; with r 0 the side 1); the cell 826A10 finds, its place centred as the owner (Count_bit0)
/// on the ground (Point_times20 with layer 1)
Bool spotRoundOwner( Object *obj, const Object *target, const Coord3D &point, Coord3D *spot )
{
	AttackSpotSearch s;
	if ( !initAttackSpot( s, obj, target, point ) )
		return false;
	const Coord3D *o = obj->getPosition();
	// (F3-3b fix) our cells: the owner's cell 1 / PATHFIND_CELL_SIZE_F of its place; r and the budget's extra counted
	// in the original's cells of 20 (0.05), then doubled (r) / four times (the area)
	// (P-B PF-08, SPOT20) on the 20-unit cells: the original's own numbers (0.05, r = r20, [CE3E2C+24] + (r - 1)^2)
	const Real k = s.g20 ? 0.05f : 1.0f / PATHFIND_CELL_SIZE_F;
	const Int cx = (Int)( o->x * k + 0.5f ), cy = (Int)( o->y * k + 0.5f );
	const Int r20 = (Int)( 0.05f * RA3WeaponTemplate::of(s.weapon->getTemplate()).getRA3MinimumAttackRange() );
	const Int r = s.g20 ? r20 : 2 * r20;
	Int budget = s.g20 ? spotRingCells() : ATTACK_SPOT_RING_CELLS, side = 1;
	if ( r != 0 )
	{
		side = 2 * r + 1;
		budget += ( s.g20 ? 1 : 4 ) * ( r20 - 1 ) * ( r20 - 1 );
	}
	Int x = 0, y = 0;
	if ( !spotRings( s, cx, cy, budget, side, -r, -r, &x, &y ) )
		return false;
	*spot = s.g20 ? RA3Pathfinder::get()->ra3Spot20Point( obj, x, y, 1 ) : cellSpot( x, y, s.center, LAYER_GROUND );	// (SPOT20: Point_times20, layer 1)
	return true;
}

/// 7F5160 (f3e22.c E1): only for an owner of KindOf 282 CARPET_BOMBER (template +224 0x4000000): 691120 -> 690F20
/// (Generals' Pathfinder::adjustDestination, with AI+508) on the machine's point. CustomSageEngine (rules 4, E153 12-05, package 9 Kirov:
/// KB-10 / R43C-13 / T24-1, E1 + E2 + E3; claude_docs/pkg9_1205.md) a CARPET_BOMBER (its RA3KindOf: the Kirov) takes the machine's
/// point snapped where its locomotors may be (RA3Pathfinder::adjustGoalNearestRA3, no pick: 690F20 with 0) as its spot: attackSpot then
/// tries neither 82B560 nor 82B7D0 (t24: the target's 20-unit cell point, the Kirov over it, its bombs by the turret's BlindFire).
/// 690F20 and 6B1580 are one search for all, an aircraft's too (RA3Pathfinder::adjustGoalNearestRA3, E1). CSE_RA3_CARPET_BOMBER_OLD=1: never, as before
Bool carpetBomberSpot( Object *obj, const Coord3D &point, Coord3D *spot )
{
	static const Int s_carpetBomber = RA3GameObjectTemplate::kindOfBit( "CARPET_BOMBER" );
	if ( s_carpetBomber < 0 || obj == nullptr || spot == nullptr || !RA3Pathfinder::ra3Rules4Game() ||
		!RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit( s_carpetBomber ) )
		return false;
	if ( CSE_LOGIC_ENV("CSE_RA3_CARPET_BOMBER_OLD") && CSE_LOGIC_ENV("CSE_RA3_CARPET_BOMBER_OLD")[0] == '1' )
		return false;
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr || TheAI == nullptr || TheAI->pathfinder() == nullptr )
		return false;
	Coord3D p = point;
	if ( !RA3Pathfinder::get()->adjustGoalNearestRA3( obj, ai->getPathfindLocoProps(), &p, FALSE ) )
		return false;
	*spot = p;
	return true;
}

/// 82B930's attack spot (IDA round 22 A 22.1.6 / change 12, f3e22.c E1): 7F5160, then 82B560, then 82B7D0; the first
/// that finds one gives it. CSE_RA3_ATTACK_SPOT_OLD=1: none (Generals' attack path, F3-1's old way 1)
Bool attackSpot( Object *obj, const Object *target, const Coord3D &point, Coord3D *spot )
{
	if ( attackSpotOld() || TheAI == nullptr || TheAI->pathfinder() == nullptr )
		return false;
	return carpetBomberSpot( obj, point, spot ) || spotAlongLine( obj, target, point, spot )
		|| spotRoundOwner( obj, target, point, spot );
}

/// 85 UnitAICreateAttackPathState (8036B0's and 803970's; enter 82B930, fair.c E1; update as 803CB0's 85, 7F51E0).
/// 82B930 (IDA round 22 A 22.1.6, f3e22.c E1): unless the AI circles (vt+592: false but for RA3JetAIUpdate, change 15;
/// ours never) and unless the goal object runs away and is not inside the minimum range (80DB80 / 6FEA10), or the
/// template's +226 0x1, or the weapon's bit 6 (+172: IGNORE_TARGET_AS_OBSTACLE by the schema's order, E2; neither
/// imported: not ours), the weapon set's update (not ours) and the attack spot (attackSpot: 7F5160, 82B560, 82B7D0, for
/// a goal object or the point); with one, the plain move there (7A9580: ours requestPath; the team path's turn,
/// locomotor +164, not ours); without, 7EE790 (AI+396, the minimum range's share: not ours) and AIInternal_moveShared
/// to the goal (ours, F3-1's old way 1: Generals' attack path, AIUpdateInterface::requestAttackPath: to a place the
/// current weapon reaches the goal object, or the point, from). A goal object that runs away (and the others above):
/// the plain path to the machine's point (7A9580, no spot). Without a weapon ours the point's path (requestPath; the
/// original: no spot, AIInternal_moveShared). Dir_if268 (the facing to the spot) not ours. The answer as 7F51E0
/// (waiting: go on; no path: failure; else success). CSE_RA3_ATTACK_SPOT_OLD=1: no spot (F3-2)
/// (82B930, E1 + E2) a CanReverseMove one that has what it attacks in front of it and the spot more than 135 degrees off its facing backs up to it.
/// CSE_RA3_ATTACK_REVERSE_OLD=1: it turns round, as before
static Bool backsUpTo( const Object *obj, const Coord3D &goal, const Coord3D &spot )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	if ( !stateOf112( CSE_LOGIC_ENV("CSE_RA3_ATTACK_REVERSE_OLD") ) || loco == nullptr || !loco->ra3CanReverseMove() )
		return FALSE;
	const Coord3D *at = obj->getPosition(), *facing = obj->getUnitDirectionVector2D();
	return ( goal.x - at->x ) * facing->x + ( goal.y - at->y ) * facing->y > 0.0f &&
		fabs( ThePartitionManager->getRelativeAngle2D( obj, &spot ) ) > 0.75f * PI;
}

class RA3CreateAttackPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CreateAttackPathState, "RA3CreateAttackPathState" )
public:
	RA3CreateAttackPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr )
			return STATE_FAILURE;
		const Object *goalObj = getMachineGoalObject();
		Coord3D pos = *getMachineGoalPosition();
		if ( RA3Pathfinder::ra3OrderClaimOn() )	// (82B930: its goal claimed with 0: no more one of those the order sent)
			RA3Pathfinder::get()->setGoalExtra( obj, 0 );
		const SageMachine *root = dynamic_cast<const SageMachine *>( ai->getRootStateMachine() );
		if ( root != nullptr && root->getMode() == 16 && rauGunshipFsmOn() )
		{
			// Uprising AIGunshipCreateAttackPathState (0x80DB10): fly to the clockwise tangent entry point on the
			// OrbitRadius / CirclingRadius orbit around the target so starboard broadside turrets (270d) and nose cannon engage cleanly.
			const Coord3D *targetPt = goalObj != nullptr ? goalObj->getPosition() : &pos;
			const RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor();
			Real radius = 0.0f;
			if ( !rauAiFsmOld() )
				radius = (Real)fabs( RA3AIUpdateInterface::fromAI(ai)->ra3LocomotorSetCirclingRadius( LOCOMOTORSET_ATTACKING ) );
			if ( radius <= 0.0f && loco != nullptr )
				radius = (Real)fabs( loco->getCirclingRadius() );
			Real ux = obj->getPosition()->x - targetPt->x;
			Real uy = obj->getPosition()->y - targetPt->y;
			const Real len = (Real)sqrt( ux * ux + uy * uy );
			if ( len > 0.001f )
			{
				ux /= len;
				uy /= len;
			}
			else
			{
				ux = Cos( obj->getOrientation() );
				uy = Sin( obj->getOrientation() );
			}
			Coord3D entry = *targetPt;
			entry.x += uy * radius;
			entry.y -= ux * radius;
			entry.z = obj->getPosition()->z;
			if ( loco != nullptr )
				ai->setPathExtraDistance( 2.0f * loco->getMaxSpeedForCondition( BODY_PRISTINE ) );
			ai->requestPath( &entry, FALSE );
			ai->friend_startingMove();
			return answer();
		}
		const Weapon *weapon = firstInUse( obj );
		const Bool runsAway = goalObj != nullptr && !insideMinimumRange( weapon, obj, goalObj )
			&& targetRunsAway( obj, goalObj );
		// (82B930 -> 6DD230 -> 6B30A0, E1) the place it goes for is claimed before the path is asked for, with 0, so that who looks for one after
		// it in this frame takes another. CSE_RA3_ATTACK_CLAIM_OLD=1: not, as before
		const auto claim = [obj]( const Coord3D &place )
		{
			if ( RA3Pathfinder::ra3OrderClaimOn() && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ATTACK_CLAIM_OLD") ) )
				RA3Pathfinder::get()->updateGoal( obj, &place, TheTerrainLogic->getLayerForDestination( &place ) );
		};
		// (rules 4, S-E3 = SM-13 W-7; 82B930, r22 A 22.1.6 / r27 C W-7, E1) a circling AI (vt+592: JetAI CirclesForAttack on the
		// winged mover, RA3AIUpdateInterface::ra3CirclePathOn) takes no attack spot and no "runs away" plain path: its path is
		// 786C80's (computeAttackPath's air branch). CSE_RA3_W_ATTACKPATH_OLD=1: as below
		if ( weapon != nullptr && RA3AIUpdateInterface::ra3CirclePathOn( obj ) )
		{
			claim( pos );
			ai->requestAttackPath( goalObj != nullptr ? goalObj->getID() : INVALID_ID, &pos );
			ai->friend_startingMove();
			return RA3Mover::startFacingNew() ? STATE_CONTINUE : answer();
		}
		Coord3D spot;
		Bool backwards = FALSE;
		// CustomSageEngine (rules 4, E275 12-18, TARGET_OBSTACLE: WPN-15, Flags bit 6 IGNORE_TARGET_AS_OBSTACLE, 82B930, E1 + E2) skip attackSpot
		// and request a plain path straight to the target (Tanya's C4, range 1). CSE_RA3_TARGET_OBSTACLE_OLD=1: search attackSpot, as before
		// (82B930, E1) and these are asked with a target alone: a place is looked for to shoot at a place. Without one the way it asks for goes to the machine's
		// point, the place 83 picked, not to the target's middle. CSE_RA3_ATTACK_PATH_STEPS_OLD=1: as before
		const Bool steps = stateOf112( CSE_LOGIC_ENV("CSE_RA3_ATTACK_PATH_STEPS_OLD") );
		const Bool ignoreTargetObs = weapon != nullptr && ( goalObj != nullptr || !steps ) && RA3WeaponTemplate::ra3TargetObstacleOn() &&
			RA3WeaponTemplate::of(weapon->getTemplate()).isRA3IgnoreTargetAsObstacle();
		// (82B930, E1) nor does one that crushes buildings look for a place to shoot from. CSE_RA3_CRUSHER_PATH_OLD=1: it does
		const Bool crushes = goalObj != nullptr && stateOf112( CSE_LOGIC_ENV("CSE_RA3_CRUSHER_PATH_OLD") ) &&
			RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "CRUSH_CRUSHABLE_BUILDINGS" );
		if ( weapon == nullptr || runsAway || ignoreTargetObs || crushes )
		{
			Coord3D to = ( ignoreTargetObs && goalObj != nullptr ) ? *goalObj->getPosition() : pos;
			claim( to );
			ai->requestPath( &to, FALSE );
		}
		else if ( attackSpot( obj, goalObj, pos, &spot ) )
		{
			backwards = backsUpTo( obj, pos, spot );
			claim( spot );
			ai->requestPath( &spot, FALSE );
		}
		// (23, CSE_RA3_ATTACK_SEARCH_OLD; 82B930 -> 7A95F0, E1: AI+1076 = 2) no spot: an attack path, by the original's own ATTACK search (the
		// units it serves; those in the air as before)
		else if ( RA3Pathfinder::ra3NoGeneralsZones() && !( RA3Pathfinder::ra3AttackSearchOn()
			&& RA3Pathfinder::get()->ra3Grid20On( obj, ai->getLocomotorSetValidSurfaces(), TRUE ) ) )
		{
			// (P-B PF-09; CSE_RA3_GENERALS_ZONES_OLD) without Generals' zones no attack path: the original's (82B930 without a
			// spot: AIInternal_moveShared) the move to the goal, the object's place or the point
			Coord3D to = goalObj ? *goalObj->getPosition() : pos;
			claim( to );
			ai->requestPath( &to, FALSE );
		}
		else if ( goalObj )
		{
			claim( pos );
			if ( !steps )
				goalObj->getGeometryInfo().getCenterPosition( *goalObj->getPosition(), pos );
			ai->requestAttackPath( goalObj->getID(), &pos );
		}
		else
		{
			claim( pos );
			ai->requestAttackPath( INVALID_ID, &pos );
		}
		ai->friend_startingMove();
		if ( backwards )
			RA3AIUpdateInterface::fromAI(ai)->setRA3ReverseMove( TRUE );
		// (82B930, E1) every way out of it is 0: the path is looked at in the next frame (801FE0), while the mover already goes along it
		return RA3Mover::startFacingNew() ? STATE_CONTINUE : answer();
	}
	virtual StateReturnType update() override { return answer(); }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
private:
	StateReturnType answer()
	{
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai == nullptr )
			return STATE_FAILURE;
		if ( ai->isWaitingForPath() )
			return STATE_CONTINUE;
		if ( ai->getPath() == nullptr )
			return STATE_FAILURE;
		if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_PATH_FROM_ASKED_OLD") ) )	// (801FE0 -> 7F51E0, E1: its update is UnitAICreatePathState's)
			RA3AIUpdateInterface::fromAI(ai)->ra3CursorToPlace();
		return STATE_SUCCESS;
	}
};
RA3CreateAttackPathState::~RA3CreateAttackPathState() { }

/// the cell test of 69FED0's walk (Cell_findChain's, with the context 688370 builds: not exported; ours Generals'
/// attackBlockedByObstacleCallback, keeping the blocker's id): a structure's cell (CELL_OBSTACLE) that is not the
/// owner's, the target's, the target's cell's, the owner's container's, nor see-through; the first cells skipped (3
/// when the owner is not on the ground). Generals' slaver tests are not ours
struct WallLine
{
	const Object *obj;
	const Object *victim;
	const PathfindCell *victimCell;
	ObjectID container;
	Int skip;
	ObjectID blocker;
	// CustomSageEngine (rules 4, E200 12-07, 8b-1 UNIT_LOS_CELL) for wallCellBlocks697930 only (wallCellBlocks does not read them)
	ObjectID containerOuter = INVALID_ID;   ///< the owner's container's container
	ObjectID slaver = INVALID_ID;           ///< (+0x38C: R47A-8) the owner's slaver (its SlavedUpdate's)
	ObjectID victimSlaver = INVALID_ID;     ///< (687F10: R47A-8) the target's slaver (its SlavedUpdate's)
	Bool over = FALSE;                      ///< (68A3C0) the owner CAN_SHOOT_OVER_WALLS or AIRBORNE_TARGET
	const Weapon *weapon = nullptr;         ///< (6FB720 with -1: firstInUse)
	Bool weaponFlag = FALSE;                ///< its ATTACK_NEEDS_LINE_OF_SIGHT as 69FED0's gate read it
	Coord3D to = { 0.0f, 0.0f, 0.0f };      ///< (ctx +0x20) the place looked at
	ObjectID hit = INVALID_ID;              ///< (CSE_DIAG_LOS, prints only) the last cell's object looked at
};
Int wallCellBlocks( Pathfinder *pathfinder, PathfindCell *from, PathfindCell *to, Int toX, Int toY, void *userData )
{
	WallLine *d = (WallLine *)userData;
	if ( d->skip > 0 )
	{
		--d->skip;
		return 0;
	}
	if ( to == nullptr || to->getType() != PathfindCell::CELL_OBSTACLE )
		return 0;
	if ( to->isObstaclePresent( d->obj->getID() ) || ( d->victim && to->isObstaclePresent( d->victim->getID() ) ) )
		return 0;
	if ( d->container != INVALID_ID && to->isObstaclePresent( d->container ) )
		return 0;
	if ( to->isObstacleTransparent() )
		return 0;
	if ( d->victimCell && to->isObstaclePresent( d->victimCell->getObstacleID() ) )
		return 0;
	d->blocker = to->getObstacleID();
	return 1;
}

/// CustomSageEngine (rules 4, E200 12-07, 8b-1 UNIT_LOS_CELL: R32-02 (2) 697930, E1; R47A-7 697DD8 the only writer of the blocker, E2 + E1; R47A-8
/// 687F10 / +0x38C the SlavedUpdate's slaver, E2 + E1; R47T3-5 t47g, E3; CSE_RA3_UNIT_LOS_CELL_OLD) the switch (unset: the original's
/// cell test below, under rules 4 only)
Bool losCellNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_UNIT_LOS_CELL_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// (E200, R47A-8: Object +0x38C = the behaviour interface slot 34, non-null only for SlavedUpdate, vt+0 its +0x28 the master) its
/// slaver (the first SlavedUpdateInterface of its modules); none: INVALID_ID
ObjectID losSlaverOf( const Object *o )
{
	if ( o == nullptr )
		return INVALID_ID;
	for ( BehaviorModule **u = o->getBehaviorModules(); u && *u; ++u )
		if ( SlavedUpdateInterface *s = ( *u )->getSlavedUpdateInterface() )
			return s->getSlaverID();
	return INVALID_ID;
}

/// (E200, CSE_RA3_UNIT_LOS_CELL_OLD) 69FED0's cell test as the original's 697930 (R32-02 (2), in its order), on the cells of 20
/// (ViewCell20; ours of 10 with CSE_RA3_VIEW_GRID_OLD=1 alone); an owner off the ground does not look at the first 3 (69FED0: the context's +16, E1):
///   - not a structure's cell (CELL_OBSTACLE whose object is a STRUCTURE, not a CRUSHABLE_OBSTACLE (type 9), a PROJECTILE nor a
///     DO_NOT_CLASSIFY: the original's types 4 / 10) -> not blocked;
///   - the owner's, the target's, the target's slaver's (687F10), the owner's container's or its container's, the owner's slaver's
///     (+0x38C), a CAN_SEE_THROUGH_STRUCTURE one -> not;
///   - the target's cell's object: not when the target has an AI that does not ignore it (getIgnoredObstacleID: 6F0360), else on;
///   - a HARVESTER target with an AI, this the obstacle it ignores (H): not when ((o.x - H.x)(t.x - H.x) + (o.z - H.z)(t.z - H.z))
///     + (o.y - H.y)(t.y - H.y) > 0 (o the owner's position, t the target's; single precision, in this order);
///   - its object gone -> blocked, no blocker;
///   - not one of the six wall kinds (WALK_ON_TOP_OF_WALL, WALL_UPGRADE, WALL_PIECE, WALL_HUB, WALL_SEGMENT, WALL_GATE) -> blocked
///     when !over || !weapon || the weapon's flag, with no blocker (a house blocks the view: 2000 -> 37, not the attack on it, 10);
///   - a wall: not when the owner is off the ground or the wall UNPACKING (status 162); a target off the ground -> not; an owner
///     neither CAN_SHOOT_OVER_WALLS nor in the air (with a target) -> blocked, the wall the blocker (the only place it is written);
///     over it: not when the target is farther from the cell's corner (flat; the corner (10 x, 10 y) of ours, not the centre: as
///     the original's) than the owner, nor when the target's highest contact point (its +0x190, 98C300; CSE_RA3_WALL_AIM_TOP_OLD=1: its top,
///     as before) is above the wall's top, else blocked; no target: over, a weapon without the flag -> not when the place is farther than the
///     owner from the corner (3D, the corner's z 0), else blocked
/// (21e) the cells of the original (RA3PathGrid) are its print map itself: ViewCell20; ViewCell10 is CSE_RA3_VIEW_GRID_OLD=1's
struct ViewCell10
{
	const PathfindCell *cell;
	const PathfindCell *target;		///< the target's cell
	Int x, y;
	Bool structure() const { return cell != nullptr && cell->getType() == PathfindCell::CELL_OBSTACLE; }
	ObjectID owner() const { return cell->getObstacleID(); }
	Bool isOf( ObjectID id ) const { return cell->isObstaclePresent( id ); }
	Bool seeThrough( const Object * ) const { return cell->isObstacleTransparent(); }
	ObjectID targetOwner() const { return target != nullptr ? target->getObstacleID() : INVALID_ID; }
	Int unit() const { return PATHFIND_CELL_SIZE; }
};
struct ViewCell20
{
	const RA3PathGrid::RA3Cell *cell;
	const RA3PathGrid::RA3Cell *target;
	Int x, y;
	Bool structure() const { return cell->type == RA3PathGrid::RA3_TYPE_OBSTACLE || cell->type == RA3PathGrid::RA3_TYPE_CRUSHABLE_WALL; }
	ObjectID owner() const { return cell->owner; }
	Bool isOf( ObjectID id ) const { return id != INVALID_ID && cell->owner == id; }	// (687D10)
	Bool seeThrough( const Object *b ) const { return b != nullptr && b->isKindOf( KINDOF_CAN_SEE_THROUGH_STRUCTURE ); }	// (info +36 bit 1)
	ObjectID targetOwner() const { return target != nullptr ? target->owner : INVALID_ID; }
	Int unit() const { return 20; }
};
/// (its +0x190 = its geometry's +128) how high over its place it is seen: 0.67 of its top, or a higher contact point of the data's
Real losHighestPoint( const Object *o )
{
	const Real top = losGeomTop( o );
	const char *v = CSE_LOGIC_ENV("CSE_RA3_WALL_AIM_TOP_OLD");
	if ( Sage::tiberiumGame() || ( v != nullptr && v[0] == '1' ) )
		return top;
	return RA3GeometryInfo::of( o->getTemplate() ).getHighestContactPoint( top );
}

template <class C> Int wallCellRule697930( const C &cell, WallLine *d )
{
	if ( d->skip > 0 )
	{
		--d->skip;
		return 0;
	}
	if ( !cell.structure() )
		return 0;
	static const LosKind structure( "STRUCTURE" ), crushable( "CRUSHABLE_OBSTACLE" ), projectile( "PROJECTILE" ),
		doNotClassify( "DO_NOT_CLASSIFY" ), harvester( "HARVESTER" );
	static const LosKind walls[] = { LosKind( "WALK_ON_TOP_OF_WALL" ), LosKind( "WALL_UPGRADE" ), LosKind( "WALL_PIECE" ),
		LosKind( "WALL_HUB" ), LosKind( "WALL_SEGMENT" ), LosKind( "WALL_GATE" ) };
	const ObjectID id = cell.owner();
	d->hit = id;
	Object *b = id != INVALID_ID ? TheGameLogic->findObjectByID( id ) : nullptr;
	// (6A7900: what the original prints as type 4 / 10)
	if ( b != nullptr && ( !structure.of( b ) || crushable.of( b ) || projectile.of( b ) || doNotClassify.of( b ) ) )
		return 0;
	if ( cell.isOf( d->obj->getID() ) || ( d->victim && cell.isOf( d->victim->getID() ) ) )
		return 0;
	if ( d->victimSlaver != INVALID_ID && cell.isOf( d->victimSlaver ) )
		return 0;
	if ( ( d->container != INVALID_ID && cell.isOf( d->container ) )
		|| ( d->containerOuter != INVALID_ID && cell.isOf( d->containerOuter ) )
		|| ( d->slaver != INVALID_ID && cell.isOf( d->slaver ) ) )
		return 0;
	if ( cell.seeThrough( b ) )
		return 0;
	// (the target's cell's object: only when the target's AI ignores it)
	if ( cell.targetOwner() != INVALID_ID && cell.isOf( cell.targetOwner() ) )
	{
		const AIUpdateInterface *tai = d->victim ? d->victim->getAI() : nullptr;
		if ( tai != nullptr && tai->getIgnoredObstacleID() != cell.targetOwner() )
			return 0;
	}
	// (a harvester target's dot rule)
	if ( d->victim && harvester.of( d->victim ) && d->victim->getAI() != nullptr )
	{
		const ObjectID ignored = d->victim->getAI()->getIgnoredObstacleID();
		const Object *h = ignored != INVALID_ID && cell.isOf( ignored ) ? TheGameLogic->findObjectByID( ignored ) : nullptr;
		if ( h != nullptr )
		{
			const Coord3D &o = *d->obj->getPosition(), &t = *d->victim->getPosition(), &hp = *h->getPosition();
			const Real dot = ( ( o.x - hp.x ) * ( t.x - hp.x ) + ( o.z - hp.z ) * ( t.z - hp.z ) ) + ( o.y - hp.y ) * ( t.y - hp.y );
			if ( dot > 0.0f )
				return 0;
		}
	}
	if ( b == nullptr )
		return 1;
	Bool wall = FALSE;
	for ( const LosKind &k : walls )
		if ( k.of( b ) )
		{
			wall = TRUE;
			break;
		}
	if ( !wall )
		return ( !d->over || d->weapon == nullptr || d->weaponFlag ) ? 1 : 0;
	static const Int unpacking = RA3WeaponStatuses::statusIndex( "UNPACKING" );
	if ( d->obj->getLayer() != LAYER_GROUND || ( unpacking >= 0 && RA3WeaponStatuses::isOn( b, unpacking ) ) )
		return 0;
	const Real cx = (Real)(UnsignedInt)( cell.x * cell.unit() ), cy = (Real)(UnsignedInt)( cell.y * cell.unit() );
	const Coord3D &o = *d->obj->getPosition();
	if ( d->victim )
	{
		if ( d->victim->getLayer() != LAYER_GROUND )
			return 0;
		if ( !d->over )
		{
			d->blocker = b->getID();
			return 1;
		}
		const Coord3D &t = *d->victim->getPosition();
		if ( ( t.x - cx ) * ( t.x - cx ) + ( t.y - cy ) * ( t.y - cy ) > ( o.x - cx ) * ( o.x - cx ) + ( o.y - cy ) * ( o.y - cy ) )
			return 0;
		if ( t.z + losHighestPoint( d->victim ) > b->getPosition()->z + losGeomTop( b ) )
			return 0;
		return 1;
	}
	if ( d->over && d->weapon != nullptr && !d->weaponFlag )
	{
		const Coord3D &p = d->to;
		if ( p.z * p.z + ( p.x - cx ) * ( p.x - cx ) + ( p.y - cy ) * ( p.y - cy ) > o.z * o.z + ( o.x - cx ) * ( o.x - cx ) + ( o.y - cy ) * ( o.y - cy ) )
			return 0;
	}
	return 1;
}

Int wallCellBlocks697930( Pathfinder *pathfinder, PathfindCell *from, PathfindCell *to, Int toX, Int toY, void *userData )
{
	WallLine *d = (WallLine *)userData;
	const ViewCell10 cell = { to, d->victimCell, toX, toY };
	return wallCellRule697930( cell, d );
}
Bool viewGridNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_VIEW_GRID_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( v != nullptr && v[0] == '1' );
}
Bool viewLayersNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_VIEW_LAYERS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( v != nullptr && v[0] == '1' );
}

/// CustomSageEngine (rules 4, base package 2a M-69) CSE_RA3_KINDOF_NAMED_OLD=1: the KindOfs 69FED0 reads by name left out (as before)
Bool kindOfNamedOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_KINDOF_NAMED_OLD") && CSE_LOGIC_ENV("CSE_RA3_KINDOF_NAMED_OLD")[0] == '1';
	return old;
}

/// CustomSageEngine (rules 4, E89 11-29; CSE_RA3_WEAPON_LOS_FLAG_OLD) the weapon's ATTACK_NEEDS_LINE_OF_SIGHT (the template's +172 bit 4) as
/// the import reads it by its bit (RA3LineOfSightFlag), for the skirmish AI micromanager's view test (8963A0 -> 6A01A0: its
/// DEMOLISH_WALL); =1, or not rules 4: as before (never: the import's flagNamed was never true for a weapon). The units' own
/// view tests (6A01A0 from the attack states, 7F7990) read the flag too since E152 (unitLosNew); before, on, they moved the
/// trace-calibrated debris_t22g2 away from the original (the smoke e89ams1, claude_docs/aimicro_1129.md): our cell test there
/// is Generals' (688370's context not exported)
Bool microLineOfSight( const WeaponTemplate *t )
{
	if ( !RA3WeaponTemplate::of(t).isRA3LineOfSightFlag() )
		return false;
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_WEAPON_LOS_FLAG_OLD") && CSE_LOGIC_ENV("CSE_RA3_WEAPON_LOS_FLAG_OLD")[0] == '1';
	return RA3Pathfinder::ra3Rules4Game() && !old;
}

/// 6A01A0 -> 69FED0 (IDA round 22 A 22.1.5 / change 11, f3e22.c E1): Generals'
/// Pathfinder::isAttackViewBlockedByObstacle with the blocker's id (*blocker; none: the terrain, or nothing). No when
/// the pathfinder's map is not ready (ours: no cells, nothing found) or the AI data's +207 (Generals'
/// m_attackUsesLineOfSight) is off. With a weapon (the current one): no unless its template's flag bit 4 (+172, Flags:
/// WeaponFlagsType's ATTACK_NEEDS_LINE_OF_SIGHT by the schema's order, E2; 133 of the 337 weapons; imported since F3-3:
/// isRA3AttackNeedsLineOfSight); the terrain in the way (719D10 / 6FECA0: ours
/// Weapon::isClearGoalFiringLineOfSightTerrain) -> yes, no blocker; a target that is AIRBORNE_TARGET (status 7) -> no.
/// The owner's KindOf 250 LINE_OF_SIGHT_IGNORES_BUILDINGS -> no, and two layers with a bridge (2..15) on either side
/// whose ends Point_classify alike -> yes: neither ours. A line of no length -> no. Else 69F260: the cells along the
/// line (ours Pathfinder::iterateCellsAlongLine) on the target's layer (the owner's when that is the ground and the
/// owner is not), the two ends in order (5BA910, 820830 / 81FB00 pass 1: the lower x, then y, first), with
/// wallCellBlocks
Bool attackViewBlocker( Object *obj, const Coord3D &from, const Object *target, const Coord3D &to, ObjectID *blocker, Bool aiMicro )
{
	*blocker = INVALID_ID;
	RA3Pathfinder *pathfinder = RA3Pathfinder::get();
	if ( pathfinder == nullptr || !TheAI->getAiData()->m_attackUsesLineOfSight )
		return false;
	const Weapon *weapon = firstInUse( obj );
	Bool losFlag = FALSE;
	if ( weapon )
	{
		// (E89, CSE_RA3_WEAPON_LOS_FLAG_OLD: the micromanager's test by the flag's bit; the units' as before)
		// CustomSageEngine (rules 4, E152 12-05, package 8A, AIM-2b; CSE_RA3_UNIT_LOS_OLD) the units' own tests by the flag's bit too
		losFlag = aiMicro ? microLineOfSight( weapon->getTemplate() )
			: unitLosNew() ? RA3WeaponTemplate::of(weapon->getTemplate()).isRA3LineOfSightFlag() : RA3WeaponTemplate::of(weapon->getTemplate()).isRA3AttackNeedsLineOfSight();
		if ( !losFlag )
			return false;
		// (E152, CSE_RA3_UNIT_LOS_TERRAIN_OLD) the ends as 719D10 / 6FECA0 (losTerrainClear)
		const Bool clear = losTerrainNew() ? losTerrainClear( obj, from, target, to )
			: target ? weapon->isClearGoalFiringLineOfSightTerrain( obj, from, target )
			: weapon->isClearGoalFiringLineOfSightTerrain( obj, from, to );
		if ( !clear )
		{
			if ( losDiag() && !aiMicro )    // (E152, CSE_DIAG_LOS: prints only)
				fprintf( stderr, "[los] f%u %u %s -> %u from %.1f %.1f to %.1f %.1f: terrain\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
					obj->getTemplate()->getName().str(), target ? (unsigned)target->getID() : 0u, from.x, from.y, to.x, to.y );
			return true;
		}
		if ( target && target->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) )
			return false;
	}
	// CustomSageEngine (rules 4, base package 2a M-69; IDA r32 F3-3, E2: 69FED0) the owner's KindOf 250 LINE_OF_SIGHT_IGNORES_BUILDINGS (its
	// template's Red Alert 3 KindOfs, RA3KindOf; the bit by the game's table): nothing blocks its view (the first of the two rules
	// above that were neither ours; the bridge layers' is still not). CSE_RA3_KINDOF_NAMED_OLD=1: as before
	if ( RA3Pathfinder::ra3Rules4Game() && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOf() && !kindOfNamedOld() )
	{
		static const Int s_losIgnoresBuildings = RA3GameObjectTemplate::kindOfBit( "LINE_OF_SIGHT_IGNORES_BUILDINGS" );
		if ( RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit( s_losIgnoresBuildings ) )
			return false;
	}
	// (69FED0, E1) the two on different layers, one of them a bridge's, and both their places at the higher one's height on one layer (85F8C0):
	// the deck is between them
	if ( target && viewLayersNew() && obj->getLayer() != target->getLayer() && ( (Int)obj->getLayer() >= 2 || (Int)target->getLayer() >= 2 ) )
	{
		Coord3D a = from, b = to;
		a.z = b.z = to.z > from.z ? to.z : from.z;
		if ( pathfinder->ra3LayerOfPoint( a ) == pathfinder->ra3LayerOfPoint( b ) )
			return true;
	}
	const Real dx = from.x - to.x, dy = from.y - to.y;
	if ( dx * dx + dy * dy < 0.0001f )
		return false;
	WallLine line;
	line.obj = obj;
	line.victim = target;
	PathfindLayerEnum layer = target ? target->getLayer() : LAYER_GROUND;
	const Bool grid = viewGridNew() && losCellNew() && pathfinder->ra3Spot20Cells();
	const RA3PathGrid::RA3Cell *targetCell = grid && to.x >= 0.0f
		? pathfinder->ra3CellL( (Int)layer >= 2 ? (Int)layer : 1, (Int)( to.x * 0.05f ), (Int)( to.y * 0.05f ) ) : nullptr;	// (546200)
	line.victimCell = pathfinder->getCell( layer, &to );
	const Object *container = obj->getContainedBy();
	line.container = container ? container->getID() : INVALID_ID;
	line.skip = 0;
	line.blocker = INVALID_ID;
	// CustomSageEngine (rules 4, E200 12-07, 8b-1 UNIT_LOS_CELL; CSE_RA3_UNIT_LOS_CELL_OLD) what 697930 reads besides (wallCellBlocks697930)
	if ( losCellNew() )
	{
		static const LosKind overWalls( "CAN_SHOOT_OVER_WALLS" );
		const Object *outer = container ? container->getContainedBy() : nullptr;
		line.containerOuter = outer ? outer->getID() : INVALID_ID;
		line.slaver = losSlaverOf( obj );
		line.victimSlaver = losSlaverOf( target );
		line.over = overWalls.of( obj ) || obj->testStatus( OBJECT_STATUS_AIRBORNE_TARGET );
		line.weapon = weapon;
		line.weaponFlag = losFlag;
		line.to = to;
	}
	if ( obj->getLayer() != LAYER_GROUND )
	{
		line.skip = 3;
		if ( layer == LAYER_GROUND )
			layer = obj->getLayer();
	}
	const Bool fromFirst = to.x > from.x || ( from.x == to.x && to.y > from.y );
	// (E200, CSE_RA3_UNIT_LOS_CELL_OLD) the original's cell test (wallCellBlocks697930); =1: wallCellBlocks, as before
	Int found = 0;
	if ( grid )
	{
		const Coord3D &a = fromFirst ? from : to, &b = fromFirst ? to : from;
		const Int L = (Int)layer >= 2 ? (Int)layer : 1;
		RA3PathGrid::ra3WalkLine( (Int)( a.x * 0.05f ), (Int)( a.y * 0.05f ), (Int)( b.x * 0.05f ), (Int)( b.y * 0.05f ), [&]( Int x, Int y ) -> Bool
		{
			const ViewCell20 cell = { pathfinder->ra3CellL( L, x, y ), targetCell, x, y };
			if ( cell.cell == nullptr )	// (off the map: the line is over)
				return TRUE;
			found = wallCellRule697930( cell, &line );
			return found != 0;
		} );
	}
	else
		found = pathfinder->ra3CellsAlongLine( fromFirst ? from : to, fromFirst ? to : from, layer,
			losCellNew() ? &wallCellBlocks697930 : &wallCellBlocks,
			&line );
	*blocker = line.blocker;
	if ( losDiag() && !aiMicro && found != 0 )    // (E152, CSE_DIAG_LOS: prints only)
	{
		const Object *b = line.blocker != INVALID_ID ? TheGameLogic->findObjectByID( line.blocker ) : nullptr;
		fprintf( stderr, "[los] f%u %u %s -> %u from %.1f %.1f to %.1f %.1f: cell, blocker %u %s\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), target ? (unsigned)target->getID() : 0u, from.x, from.y, to.x, to.y,
			(unsigned)line.blocker, b ? b->getTemplate()->getName().str() : "-" );
	}
	if ( losDiag() && !aiMicro && found != 0 && losCellNew() )    // (E200, CSE_DIAG_LOS: prints only) the cell's object 697930 met
	{
		const Object *h = line.hit != INVALID_ID ? TheGameLogic->findObjectByID( line.hit ) : nullptr;
		fprintf( stderr, "[los] f%u %u -> %u: cell 697930 object %u %s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			target ? (unsigned)target->getID() : 0u, (unsigned)line.hit, h ? h->getTemplate()->getName().str() : "-" );
	}
	return found != 0;
}

/// 7F6760 (IDA round 22 A 22.1.5 / change 11, f3e22.c E1): killing the blocker is quicker than the walk. No blocker, a
/// dead one, or no weapon (the current one): no. The shots: its health (+828 vt+60) over the weapon's damage to it
/// (714250, its nuggets against its armour: ours Weapon::estimateWeaponDamage); the time: the shots times the weapon's
/// two mean times ((min + max + 1) >> 1 each, frames, of its +236 and +240 pairs: f3d, IDA round 23 B 23.3.5 (E1):
/// PreAttackDelay and FiringDuration, as the weapon's own PreFire / Fire read them (7132E0, 79BDE0); ours their Min and
/// Max in the original's frames, made the engine's (getRA3Frames' step); CSE_RA3_PREATTACK_OLD=1 or a template without
/// Red Alert 3's times: DelayBetweenShots' mean and the FiringDuration, as F3-3); the walk: the sum of the AI's path's
/// (AI+336) legs, each squared, over
/// the locomotor's speed (743C70; 1 with none) squared. Yes when the path has no leg, or the walk is above the time. No
/// enemy, wall or anti-mask test
Bool killBlockerQuicker( Object *obj, Object *blocker )
{
	if ( blocker == nullptr || blocker->isEffectivelyDead() )
		return false;
	Weapon *weapon = const_cast<Weapon *>( firstInUse( obj ) );
	AIUpdateInterface *ai = obj->getAI();
	if ( weapon == nullptr || ai == nullptr )
		return false;
	const BodyModuleInterface *body = blocker->getBodyModule();
	// BLOCKER_SHOTS (714250, E1): its nuggets' damage against the blocker's kind in the armour that kind is made with; none: never quicker. Before (=1): the
	// weapon's estimate, which says 1 for one that does no harm
	const RA3ArmorTemplateSet *made = TheRA3ArmorTemplateStore != nullptr ? TheRA3ArmorTemplateStore->findArmorTemplateSet( blocker->getTemplate(), RA3ArmorSetFlags() ) : nullptr;
	const Real harm = RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_BLOCKER_SHOTS_OLD") ) ?
		RA3ConquerMetrics::shotDamage( RA3WeaponTemplate::cast( weapon->getTemplate() ), made != nullptr ? made->getArmorTemplate() : nullptr, blocker->getTemplate() ) :
		weapon->estimateWeaponDamage( obj, blocker );
	const Real shots = ( body ? body->getHealth() : 0.0f ) / harm;
	const WeaponTemplate *tmpl = weapon->getTemplate();
	Int frames = (Int)( RA3WeaponTemplate::of(tmpl).getAverageDelayBetweenShots() + 0.5f ) + (Int)RA3WeaponTemplate::of(tmpl).getRA3FiringDuration();
	if ( !preAttackOld() && RA3WeaponTemplate::of(tmpl).hasRA3Times() )
	{
		// (f3d, IDA round 23 B 23.3.5) +236 PreAttackDelay, +240 FiringDuration: each (Min + Max + 1) >> 1 of the original's
		// frames (15 a second), no draw (getRA3Frames would draw a random number)
		const UnsignedInt aim = ( RA3WeaponTemplate::of(tmpl).getRA3TimeMin( RA3WeaponTemplate::RA3_TIME_PREATTACK )
			+ RA3WeaponTemplate::of(tmpl).getRA3TimeMax( RA3WeaponTemplate::RA3_TIME_PREATTACK ) + 1 ) >> 1;
		const UnsignedInt fire = ( RA3WeaponTemplate::of(tmpl).getRA3TimeMin( RA3WeaponTemplate::RA3_TIME_FIRING )
			+ RA3WeaponTemplate::of(tmpl).getRA3TimeMax( RA3WeaponTemplate::RA3_TIME_FIRING ) + 1 ) >> 1;
		const Int step = LOGICFRAMES_PER_SECOND >= 30 ? LOGICFRAMES_PER_SECOND / 15 : 1;
		frames = (Int)( aim + fire ) * step;
	}
	const Real time = (Real)frames * shots;
	Path *path = ai->getPath();
	const PathNode *node = path ? path->getFirstNode() : nullptr;
	if ( node == nullptr || node->getNext() == nullptr )
		return true;
	Real walk = 0.0f;
	for ( ; node->getNext() != nullptr; node = node->getNext() )
	{
		const Coord3D *a = node->getPosition();
		const Coord3D *b = node->getNext()->getPosition();
		walk += ( b->x - a->x ) * ( b->x - a->x ) + ( b->y - a->y ) * ( b->y - a->y ) + ( b->z - a->z ) * ( b->z - a->z );
	}
	Real speed = 1.0f;
	if ( const RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
	{
		const BodyModuleInterface *own = obj->getBodyModule();
		// (743C70, E1: a whole one's, whatever has befallen it) CSE_RA3_KILL_QUICKER_SPEED_OLD=1: as it is damaged
		speed = loco->getMaxSpeedForCondition( own && !stateOf112( CSE_LOGIC_ENV("CSE_RA3_KILL_QUICKER_SPEED_OLD") ) ? own->getDamageState() : BODY_PRISTINE );
		// (743C70, E1: the locomotor's Speed as it is written, a second's, of which 75C8C0 takes 1/15; no modifier, no cap. The time below is in frames: the
		// original's own error, so it seldom shoots its way through) CSE_RA3_KILL_QUICKER_SECOND_OLD=1: a frame's
		if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_KILL_QUICKER_SECOND_OLD") ) )
			speed = loco->ra3BaseSpeed() * LOGICFRAMES_PER_SECOND;
	}
	return walk / ( speed * speed ) > time;
}

extern const SageFsm::MachineDef ATTACK_OBJECT_MACHINE;

/// 2000 UnitAIIsBlockedByWall (C518E0) and 10 UnitAIAttackBlockingObjectState (C57710) of 8036B0 (round 11 E2, round 21
/// state_defs_r21.tsv E1: 85 -> 2000; 2000 blocked -> 10, else 37; 10 -> 83 either way). IDA round 21 A item 8 (E1):
/// 2000's enter 820830: no goal, or dead, or no blocker on the line to it (Span_callM1, 6A01A0) -> 37; a blocker that
/// 7F6760 takes -> 10. 10's enter 81FB00: an attack machine (vt+80) on the blocker, the AI's and turrets' target the
/// blocker (717480); its cleanup 81FC20 gives the old goal back. F3-3 (IDA round 22 A 22.1.5 / change 11, E1): 2000
/// with attackViewBlocker (6A01A0, from the owner to the goal object) and killBlockerQuicker (7F6760). 10 (81FB00,
/// round 21 A E1): the goal's id kept; the child (vt+80 = 7EE700 -> the main machine's vt+80, E2: 81FCC0 AttackObjectStateMachine)
/// on the blocker 6A01A0 finds again; while that lives the AI's and turrets' target it (717480), else its goal is the old one.
/// WALL_CHILD (7EE700, E2) the relationship it gets is 10's own +40, which only 7F4930 writes and 81FB00 does not: 0, ENEMIES. So 7F2610 ends the
/// attack on a wall that is nobody's or a friend's at once (91 -> 9998): an error of the original, kept. CSE_RA3_WALL_CHILD_OLD=1: the blocker's own, and no
/// goal without a blocker. (The machine's +125: see attackInRange; 727690: ATTACKING is on already, 7F4930.) Update 7F49B0: the child's. Cleanup 81FC20:
/// +125 1, the AI's and turrets' target the old goal (717480), the child goes. The firing is the root's, at the AI's
/// target (weaponSetFire, change 13). CSE_RA3_ATTACK_WALL_OLD=1: 2000 finds no wall, 10 fails at once (F3-1's old way)
class RA3WallGapState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WallGapState, "RA3WallGapState" )
public:
	RA3WallGapState( StateMachine *machine, const SageFsm::StateDef &def )
		: SageState( machine, def ), m_oldGoal( INVALID_ID ) { }
	virtual StateReturnType onEnter() override
	{
		if ( attackWallOld() )
			return STATE_FAILURE;
		Object *obj = getMachineOwner();
		Object *goal = goalOf( this );
		if ( !attacksBlocker() )
		{
			ObjectID blocker = INVALID_ID;
			if ( goal == nullptr || goal->isEffectivelyDead()
				|| !attackViewBlocker( obj, *obj->getPosition(), goal, *goal->getPosition(), &blocker ) )
				return STATE_FAILURE;
			return killBlockerQuicker( obj, TheGameLogic->findObjectByID( blocker ) ) ? STATE_SUCCESS : STATE_FAILURE;
		}
		m_oldGoal = goal ? goal->getID() : INVALID_ID;
		LosWallAttackScope losScope( getMachineOwner() );	// (E200, 8b-1 UNIT_LOS_SHOT) 81FB00 clears its child's +125
		return enterChild();
	}
	virtual StateReturnType update() override
	{
		if ( attackWallOld() || !attacksBlocker() )
			return STATE_FAILURE;
		LosWallAttackScope losScope( getMachineOwner() );	// (E200, 8b-1 UNIT_LOS_SHOT) the child's +125 cleared
		return updateChild();
	}
	virtual void onExit( StateExitType status ) override
	{
		if ( attackWallOld() || !attacksBlocker() )
			return;
		setAttackTarget( getMachineOwner(), TheGameLogic->findObjectByID( m_oldGoal ), FALSE );
		releaseChild();
	}
	virtual const SageFsm::MachineDef *childDef() override
	{
		return attacksBlocker() && !attackWallOld() ? &ATTACK_OBJECT_MACHINE : nullptr;
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		Object *obj = getMachineOwner();
		Object *goal = goalOf( this );
		ObjectID id = INVALID_ID;
		Object *blocker = goal && attackViewBlocker( obj, *obj->getPosition(), goal, *goal->getPosition(), &id )
			? TheGameLogic->findObjectByID( id ) : nullptr;
		const Bool as112 = stateOf112( CSE_LOGIC_ENV("CSE_RA3_WALL_CHILD_OLD") );
		if ( blocker && !blocker->isEffectivelyDead() )
		{
			setAttackTarget( obj, blocker, FALSE );
			child->setRelationship( (Int)obj->getRelationship( blocker ) );
		}
		else if ( as112 )
			blocker = goal;
		if ( as112 )
			child->setRelationship( (Int)ENEMIES );
		child->setGoalType( 1 );
		child->setGoalObject( blocker );
		if ( blocker )
			child->setGoalPoint( blocker->getPosition(), FLT_MAX );
	}
	virtual void crc( Xfer *xfer ) override { }
	/** Xfer Method
		* Version Info
		* 1: Initial version (nothing)
		* 2: (F3-3) SageState's (10's child), then the old goal's id
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 2;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		if ( version >= 2 )
		{
			SageState::xfer( xfer );
			xfer->xferObjectID( &m_oldGoal );
		}
	}
	virtual void loadPostProcess() override { }
private:
	Bool attacksBlocker() const { return getDef().id == 10; }
	ObjectID m_oldGoal;		///< 81FB00's +44: the goal object's id as 10 began
};
RA3WallGapState::~RA3WallGapState() { }

/// 84 UnitAISetGoalPositionToTargetState (8036B0's, after 7FDD10; enter 7EF210, update 7EF2A0: IDA round 15 b2
/// state_callbacks.tsv, "refresh the machine's goal from its target; invalid if missing"): the machine's point the goal
/// object's position, failure without one; the update succeeds
class RA3SetGoalToTargetState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SetGoalToTargetState, "RA3SetGoalToTargetState" )
public:
	RA3SetGoalToTargetState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		const Object *goalObj = getMachineGoalObject();
		if ( goalObj == nullptr )
			return STATE_FAILURE;
		getMachine()->setGoalPosition( goalObj->getPosition() );
		recordGoal( dynamic_cast<SageChildMachine *>( getMachine() ), *goalObj->getPosition() );
		return goalRecordOn() ? STATE_SUCCESS : STATE_CONTINUE;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3SetGoalToTargetState::~RA3SetGoalToTargetState() { }

State *makeCreateAttackPath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3CreateAttackPathState)( machine, def ); }
State *makeWallGap( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3WallGapState)( machine, def ); }
State *makeSetGoalToTarget( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3SetGoalToTargetState)( machine, def ); }

/// 8036B0's 37 and 86 (C57E38, round 11 E2): 7FDA00 -> 83, 7FDD10(157) -> 84, 7FDEB0(201) -> 83
const SageFsm::CondDef MOVE_TO_ATTACK_OBJECT_CONDS[] =
{
	{ &noPath,         83, 0,   "no path" },
	{ &resetGoalTaken, 84, 157, "status 157 (7FDD10)" },
	{ &noWayRound,     83, 201, "no way round (status 201)" },
};

/// 8036B0 MoveToAttackObjectStateMachine (round 11 b1 state_defs.tsv, E2; the child of 1 UnitAIMoveToAttackObjectState,
/// its factory 8038F0: round 11 nested_machines.tsv; round 20 20.5.2 had it as not exported), the original's order: 83
/// the default
const SageFsm::StateDef MOVE_TO_ATTACK_OBJECT_ROWS[] =
{
	{ 83,   "UnitAIStartMoveState",               &makeStartMove,        0, 85,   EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 85,   "UnitAICreateAttackPathState",        &makeCreateAttackPath, 0, 2000, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2000, "UnitAIIsBlockedByWall",              &makeWallGap,          0, 10,   37, nullptr, 0, nullptr, 0 },
	{ 10,   "UnitAIAttackBlockingObjectState",    &makeWallGap,          0, 83,   83, nullptr, 0, nullptr, 0 },
	{ 37,   "UnitAIRotateToPathState",            &makeRotateToPath,     0, 86,   86, MOVE_TO_ATTACK_OBJECT_CONDS, 3, nullptr, 0 },
	{ 86,   "UnitAIMoveOnPathState",              &makeMoveToGoalOnPath, 0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE,
		MOVE_TO_ATTACK_OBJECT_CONDS, 3, nullptr, 0 },
	{ 84,   "UnitAISetGoalPositionToTargetState", &makeSetGoalToTarget,  0, 83,   EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef MOVE_TO_ATTACK_OBJECT_MACHINE =
{
	"MoveToAttackObjectStateMachine", 0x8036B0, MOVE_TO_ATTACK_OBJECT_ROWS,
	(UnsignedShort)( sizeof(MOVE_TO_ATTACK_OBJECT_ROWS) / sizeof(MOVE_TO_ATTACK_OBJECT_ROWS[0]) )
};

/// 803970's 37 and 86 (round 19 state_defs_r19.tsv): 7FDA00 -> 83
const SageFsm::CondDef MOVE_TO_ATTACK_POSITION_CONDS[] = { { &noPath, 83, 0, "no path" } };

/// 803970 MoveToAttackPositionStateMachine (IDA round 19 state_defs_r19.tsv, E1; the child of 1
/// UnitAIMoveToAttackPositionState, its factory 803AF0), the original's order: 83 the default
const SageFsm::StateDef MOVE_TO_ATTACK_POSITION_ROWS[] =
{
	{ 83, "UnitAIStartMoveState",        &makeStartMove,        0, 85, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAICreateAttackPathState", &makeCreateAttackPath, 0, 37, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 37, "UnitAIRotateToPathState",     &makeRotateToPath,     0, 86, 86, MOVE_TO_ATTACK_POSITION_CONDS, 1, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",       &makeMoveToGoalOnPath, 0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE,
		MOVE_TO_ATTACK_POSITION_CONDS, 1, nullptr, 0 },
};
const SageFsm::MachineDef MOVE_TO_ATTACK_POSITION_MACHINE =
{
	"MoveToAttackPositionStateMachine", 0x803970, MOVE_TO_ATTACK_POSITION_ROWS,
	(UnsignedShort)( sizeof(MOVE_TO_ATTACK_POSITION_ROWS) / sizeof(MOVE_TO_ATTACK_POSITION_ROWS[0]) )
};

/// The end of 10 and 11 ends an assist (7F49C0 and 7F6090: 6D3E20, then its second function, C1CD28 = 72AD40; E2, and E3: t47t f9819, f9948), not that of
/// 9 (801B30) nor a defence's own (7EE5B0, 7EE6D0). CSE_RA3_ASSIST_ENDS_OLD=1: theirs too
static void assistEndsHere( Object *obj, Bool atObject )
{
	if ( atObject || !RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_ASSIST_ENDS_OLD") ) )
		RA3AttackAssistResponseBehavior::assistStop( obj );
}

/// (7EE5B0, 7EE6D0, 7F73C0, 802B20; E1) mode 5's 10 / 11 / 9, 94 and 77 leave the targets as they are: an order takes them away before it runs
/// (787500, 717480: RA3AIUpdateInterface::ra3NoteOrder), HOLD_FIRE as it begins (7EED50). CSE_RA3_EXIT_TARGET_OLD=1: gone as the state is left
static Bool exitKeepsTarget()
{
	return RA3TargetRecord::on() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_EXIT_TARGET_OLD") );
}

/// 91 UnitAIAimFireAtObjectState (C54758) / 92 UnitAIAimFireAtPositionState (C50D28): enter 7EE570, update 8018A0,
/// cleanup 7EE5B0 (atk20.c E1; 92's: the same functions, IDA round 15 b2 state_callbacks.tsv, OffensiveStructure's
/// root 9; IDA round 21 A item 15, E1: C50D28's +0x10 / +0x14 / +0x1C are 91's, its +0x50 7F4630 the machine's point;
/// its +0x44 weapon getter 601580: aimWeapon since F3-3, IDA round 22 A change 8). Its update
/// never ends it (only its conditions do): 7F4650 says the body still turns -> status 27 (IS_AIMING_WEAPON; ours the
/// engine's bit, which Red Alert 3's status of that name reads) on and 7F4780's turn; else 27 off and the locomotor's
/// goal none (vt+624; the template's +204 0x400, a horde's: not ours). The enter keeps the AI's locomotor set and takes
/// 12 (ATTACKING): ours, AIUpdateInterface::updateAttackingLocomotorSet takes it while the root attacks (its set back
/// after ResubmergeDelay, not at 91's end); then 6FB400, its own place claimed. The cleanup: the set back (as above), the weapon's
/// aiming left (weapon+104 -> +12 = 0: Weapon::ra3LeftAim, IDA round 14 14.2.4), 27 off. No firing here (round 21
/// A item 1: the weapon set's, weaponSetFire from the roots; status 27 read by nobody, item 3). 8203C0's 91
/// (UnitAIAimForceFireAtObjectState) enters by 7EE650 (round 21 A item 2, E1): status 142 (FORCE_ATTACKING) on and,
/// unless the AI's command is its own (vt+648 == 2), the AI's target the goal (717480). CSE_RA3_ATTACK_AIMPOS_OFF=1: 92
/// only waits. IDA round 22 A change 15 (aivt22.c E1, capstone E2): vt+624 (slot 156, 6D9420) is AI+548 = 0 (ours
/// setLocomotorGoalNone); vt+592 (148: 82B930's and 1's "circling") false for all but RA3JetAIUpdate (F10): ours false
class RA3AimFireState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AimFireState, "RA3AimFireState" )
public:
	RA3AimFireState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( RA3Pathfinder::ra3MoveEndClaimOn() )
			RA3Pathfinder::get()->ra3ClaimOwnPlace( getMachineOwner() );	// (7EE570 / 7EE650 -> 6FB400)
		// CustomSageEngine (rules 4, LC-3; r42_result_C one-Q1-3: 7EE570 / 7EE650, E2 + E1) the set the AI has kept, ATTACKING taken
		// (none kept when that fails: the flying Sky-Wing's, LC-2); CSE_RA3_ATTACKSET_AIM_OLD=1: none
		// (AIUpdateInterface::updateAttackingLocomotorSet, as before)
		if ( AIUpdateInterface *ra3Ai = getMachineOwner()->getAI() )
		{
			m_ra3KeptSet = RA3AIUpdateInterface::fromAI(ra3Ai)->ra3AimEnterSet();
			const SageMachine *root = dynamic_cast<const SageMachine *>( ra3Ai->getRootStateMachine() );
			if ( !rauAiFsmOld() && root != nullptr && root->getMode() == 16 && rauGunshipFsmOn() && RA3Mover::wingsOn( getMachineOwner() ) )
			{
				const Bool position = aim() == AIM_POSITION;
				Object *target = position ? nullptr : goalOf( this );
				const Coord3D *at = position ? getMachineGoalPosition() : target ? target->getPosition() : nullptr;
				if ( at != nullptr )
				{
					if ( RA3JetAIUpdate *jet = RA3AIUpdateInterface::fromAI(ra3Ai)->getRA3JetAIUpdate() )
						jet->ra3SetHover( FALSE, nullptr );
					ra3Ai->setLocomotorGoalNone();
					if ( RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ra3Ai)->getRA3CurLocomotor() )
					{
						loco->ra3HoldLeave();
						Coord3D orbitCenter = *at;
						orbitCenter.z = getMachineOwner()->getPosition()->z;
						loco->ra3SetMaintainPos( orbitCenter );
					}
				}
			}
		}
		if ( aim() == AIM_FORCE_OBJECT )	// (S-D)
		{
			Object *obj = getMachineOwner();
			RA3WeaponStatuses::set( obj, "FORCE_ATTACKING", TRUE );
			AIUpdateInterface *ai = obj->getAI();
			Object *target = goalOf( this );
			if ( ai && target && ai->getLastCommandSource() != CMD_FROM_AI )
				setAttackTarget( obj, target, TRUE );
		}
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override
	{
		const Bool position = aim() == AIM_POSITION;	// (S-D)
		if ( position && attackAimPositionOff() )
			return STATE_CONTINUE;
		Object *obj = getMachineOwner();
		Object *target = position ? nullptr : goalOf( this );
		const Coord3D *at = position ? getMachineGoalPosition() : target ? target->getPosition() : nullptr;
		AIUpdateInterface *ai = obj->getAI();
		const SageMachine *root = ai ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
		// (8018A0, 801780, 7F4930; E1) this comes before its conditions are asked: with its target gone it still turns, that once, to the machine's point, where
		// the target was as the attack began. CSE_RA3_AIM_POINT_KEPT_OLD=1: nothing in that frame
		if ( at == nullptr && ai != nullptr && dynamic_cast<const SageChildMachine *>( getMachine() ) != nullptr && ( root == nullptr || root->getMode() != 16 ) &&
			stateOf112( CSE_LOGIC_ENV("CSE_RA3_AIM_POINT_KEPT_OLD") ) )
			at = getMachineGoalPosition();
		if ( at == nullptr )
			return STATE_CONTINUE;
		if ( root != nullptr && root->getMode() == 16 && rauGunshipFsmOn() && RA3Mover::wingsOn( obj ) )
		{
			// Uprising GunshipJetAttackObjectStateMachine (0x82CE30 -> 91 AIGunshipAimFireAtObjectState 0x81FCB0 -> 0x71FDC0):
			// clear hover/move goal and update winged hold center to target every frame so maintainCurrentPositionWings
			// orbits clockwise at CirclingRadius (290) keeping 270d broadside turrets and nose cannon in range.
			obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_AIMING_WEAPON ) );
			if ( RA3JetAIUpdate *jet = RA3AIUpdateInterface::fromAI(ai)->getRA3JetAIUpdate() )
				jet->ra3SetHover( FALSE, nullptr );
			ai->setLocomotorGoalNone();
			if ( RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
			{
				loco->ra3HoldLeave();
				Coord3D orbitCenter = *at;
				orbitCenter.z = obj->getPosition()->z;
				loco->ra3SetMaintainPos( orbitCenter );
			}
			return STATE_CONTINUE;
		}
		Real tolerance = 0.0f, turnBy = 0.0f;
		if ( position && ai != nullptr && RA3TurretAI::ra3SlotTurretsOn() && RA3AIUpdateInterface::rauMultiTurretOn( obj ) )
		{
			const char *multiPosOld = CSE_LOGIC_ENV( "CSE_RA3_MULTI_TURRET_POS_OLD" );
			const char *multi2Old = CSE_LOGIC_ENV( "CSE_RA3_MULTITURRET_2PLUS_OLD" );
			if ( !( multiPosOld != nullptr && multiPosOld[0] == '1' ) && !( multi2Old != nullptr && multi2Old[0] == '1' ) )
				RA3AIUpdateInterface::fromAI(ai)->ra3SetSlotTurretTargetPositions( at );
		}
		const Bool turning = aimTurn( this, at, &tolerance, &turnBy, position );
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_AIMING_WEAPON ), turning );
		if ( turning )
			aimStep( obj, tolerance, turnBy );
		else if ( AIUpdateInterface *ai = obj->getAI() )
			ai->setLocomotorGoalNone();
		// (S-D) a root's own aim (mode 5's 10 / 11 / 9): the weapon set's shot here, as UNIT_ROOT's 10 / 11 / 9 take it
		// after their child's 91 / 92 (F3's weaponSetFire: the original's weapon set fires by itself each frame at the AI's
		// target when it is in reach and aimed, IDA round 21 A 21.1, E1). Asked from here (e6sd3: without it a defence fired only
		// at its turret's idle looks, 0.8 s apart, and at the ground not at all)
		if ( dynamic_cast<SageChildMachine *>( getMachine() ) == nullptr )
			weaponSetFire( obj, target, position ? at : nullptr, aim() == AIM_FORCE_OBJECT );
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		// CustomSageEngine (rules 4, LC-3; 7EE5B0, E1) the kept set back first
		if ( AIUpdateInterface *ra3Ai = obj->getAI() )
			RA3AIUpdateInterface::fromAI(ra3Ai)->ra3AimExitSet( m_ra3KeptSet );
		m_ra3KeptSet = (Int)LOCOMOTORSET_INVALID;
		if ( RA3Weapon::ra3PreFirePerTargetSetOn() )
			RA3WeaponSet::of(obj).ra3LeftAimAll();
		else if ( Weapon *weapon = obj->getCurrentWeapon() )
			RA3Weapon::orNone(weapon).ra3LeftAim();
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_AIMING_WEAPON ) );
		// (Allied Playtest-17 #3, CSE_RA3_DEFENSE_STOP_CLEAR_OLD) a root's own aim (mode 5's 10 / 11 / 9): 11's exit 7EE6D0 (C547D8) takes
		// FORCE_ATTACKING off; the targets: exitKeepsTarget
		if ( dynamic_cast<SageChildMachine *>( getMachine() ) == nullptr &&
		     TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() )
		{
			const char *stopOld = CSE_LOGIC_ENV( "CSE_RA3_DEFENSE_STOP_CLEAR_OLD" );
			if ( !( stopOld != nullptr && stopOld[0] == '1' ) )
			{
				if ( aim() == AIM_FORCE_OBJECT )
					RA3WeaponStatuses::set( obj, "FORCE_ATTACKING", FALSE );
				assistEndsHere( obj, FALSE );
				if ( AIUpdateInterface *ai = exitKeepsTarget() ? nullptr : obj->getAI() )
				{
					ai->setCurrentVictim( nullptr );
					for ( Int i = 0; i < MAX_TURRETS; ++i )
					{
						ai->setTurretTargetObject( (WhichTurretType)i, nullptr, FALSE );
						ai->setTurretTargetPosition( (WhichTurretType)i, nullptr );
					}
					RA3AIUpdateInterface::fromAI(ai)->ra3SetSlotTurretTargets( nullptr, FALSE );
					RA3AIUpdateInterface::fromAI(ai)->ra3SetSlotTurretTargetPositions( nullptr );
				}
				obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_ATTACKING ) );
				RA3ObjectExtension::clearWeaponFiringConditions(obj);
				RA3WeaponSounds::stop( obj );
			}
		}
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 2;	// 2: (rules 4, LC-3) the kept locomotor set
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		if ( version >= 2 )
			xfer->xferInt( &m_ra3KeptSet );
	}
	virtual void loadPostProcess() override { }
private:
	Int m_ra3KeptSet = (Int)LOCOMOTORSET_INVALID;	///< (rules 4, LC-3) the locomotor set kept at the enter (7EE570's state +0x20; none: -1)
	/// (S-D) the aim kind: the row's param (AIM_*), or a root row's AIStateType (mode 5's 10 / 11 / 9, whose param is
	/// CSE_FSM_ONLY's neutral class)
	Int aim() const
	{
		const Int p = getDef().param;
		return p == AI_ATTACK_OBJECT ? AIM_OBJECT : p == AI_FORCE_ATTACK_OBJECT ? AIM_FORCE_OBJECT
			: p == AI_ATTACK_POSITION ? AIM_POSITION : p;
	}
};
RA3AimFireState::~RA3AimFireState() { }

/// 1 UnitAIMoveToAttackObjectState (C57EE8; enter 7F6B40, update 820980, cleanup 803920, atk20.c E1) and, in 8233C0,
/// 1 UnitAIMoveToAttackPositionState (C57FF0; IDA round 21 A item 14, E1: enter 7F6CA0, the child 803970 on the
/// machine's point; update 7F49B0, the child's only; cleanup 7F6D30, then status 157 off or 70D440 / 6D9320: ours 157
/// off; no conditions in 8233C0). The enter: no goal object -> failure; the child (vt+80: 8038F0 -> 8036B0 MoveToAttackObjectStateMachine;
/// the point's 803AF0 -> 803970) gets the goal object and its position, its angle none (Goal_setPoint, FLT_MAX), and
/// starts. A bridge's gatehouse: goesIntoGatehouse. One of KindOf CRUSH_CRUSHABLE_BUILDINGS (+226 0x1) may not pick (+124 0); the weapon's bit 6:
/// 6D96F0. The
/// update: no goal object -> failure; the child's step; status 115 (MATCH_TARGETS_SPEED) off, then on when the weapon
/// is a CanFireWhileMoving one (6DC3B0, +298), it does not circle (AI vt+592), the target is in reach (6F7E20, 8044E0: 7F7660's point is
/// handed on here too and read by none of the four kinds of slot, 7421B0) and it runs away (80DB80); the child's result. So who chases keeps to its target's
/// speed at the edge of its reach and shoots as it goes (test16-7b, E3: 23 frames on end, on at 176.2, off at 178.6; led it would never have been on). No
/// firing here (the weapon set's, from the roots: round 21 A item 1). The
/// cleanup (803920): nothing ignored any more (6D96F0), statuses 115 and 157 off, then 7F6D30's: the child goes, the AI's path
/// none and the move ended (friend_endingMove); the point's cleanup is 7F6D30 alone: with 157 on that goes off and the path stays.
/// CSE_RA3_ATTACK_LEAVE_OLD=1: the path always dropped, what is ignored only when this state set it.
/// CSE_RA3_MATCH_SPEED_GATE_OLD=1: 115 for any weapon. CSE_RA3_ATTACK_APPROACH_OFF=1: the child is 803CB0 (F3 old way 1)
/// (rules 4, F3 old way 5: the stances' gap) a human player's unit that took its target by itself (its AI's last command
/// from the AI: auto-acquired) and may not chase (setRA3Stance: every stance but AGGRESSIVE) does not go after it: 1's
/// enter fails, and so the attack (81FCC0: 1 -> failure), as Generals' AIAttackApproachTargetState::onEnter does (not in
/// AI_GUARD_RETALIATE; a contact weapon still goes). The original's stance roots (16 / 93 / 94 / 95: HOLD_GROUND keeps a
/// unit on HOLD_POSITION where it is) are not native yet (F5), so their rule comes from the rules-3 stand-in; so a unit on
/// HOLD_POSITION holds (stances.txt: ho). CSE_RA3_ATTACK_HOLD_OLD=1: it goes after it (as F3-1 / F3-2).
/// (F8, 2026-11-08: fix 1's old way retired for three stances) once the root of the unit's stance is native (93 / 94 /
/// 95) the stance's rule is that root's (the original's 1 has none: 94 aims and fires where it stands and never moves,
/// 95 takes no target, 93 chases), so this rule stands aside for that unit; on GUARD it stayed (16's leash had F5's gaps)
/// until round 24 B completed 16's leash: now GUARD too (CSE_RA3_GUARD_LEASH_WEAPON_OLD=1: it stays on GUARD;
/// RA3AIUpdateInterface::ra3StanceRootNative); CSE_RA3_STANCE_ROOTS_OLD=1: it holds for every stance, as before
static Bool attackMayNotChase( Object *obj, Object *target )
{
	// (7F6B40, E1: no such test, for no unit) CSE_RA3_ATTACK_ENTER_OLD=1: this rule for whoever has no root of its stance
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_ATTACK_ENTER_OLD") ) )
		return FALSE;
	if ( CSE_LOGIC_ENV( "CSE_RA3_ATTACK_HOLD_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_ATTACK_HOLD_OLD" )[0] == '1' )
		return FALSE;
	AIUpdateInterface *ai = obj->getAI();
	const Player *player = obj->getControllingPlayer();
	const Weapon *weapon = obj->getCurrentWeapon();
	if ( ai == nullptr || target == nullptr || player == nullptr || weapon == nullptr )
		return FALSE;
	if ( RA3AIUpdateInterface::fromAI(ai)->ra3StanceRootNative() )
		return FALSE;
	// (a unit in a garrison goes to a window through 1, R11.5 (2): not a chase; garrison.txt c1)
	if ( obj->getContainedBy() != nullptr )
		return FALSE;
	if ( player->getPlayerType() != PLAYER_HUMAN || ai->getCurrentStateID() == AI_GUARD_RETALIATE )
		return FALSE;
	return ai->getLastCommandSource() == CMD_FROM_AI && !ai->isAllowedToChase() && !weapon->isContactWeapon();
}

static Coord3D entryPointOf( const Object *goal );	// (6FDB80, below)
/// (7F6B40, E1; the kinds by the table 0xBD64D8, E2) a COMMANDO that can place charges, no SNIPER, sent at a bridge's gatehouse goes into it: its child goes to
/// the building's middle and not to an object, and the building is not in its way. CSE_RA3_GATEHOUSE_APPROACH_OLD=1: to the object's place, as before
static Bool goesIntoGatehouse( const Object *obj, const Object *target )
{
	static const Int gatehouse = RA3GameObjectTemplate::kindOfBit( "BRIDGE_GATEHOUSE" );
	if ( obj == nullptr || target == nullptr || !RA3GameObjectTemplate::of( target->getTemplate() ).hasKindOfBit( gatehouse ) )
		return FALSE;
	const RA3GameObjectTemplate &mine = RA3GameObjectTemplate::of( obj->getTemplate() );
	return mine.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_COMMANDO ) && mine.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CAN_PLACE_CHARGE )
		&& !mine.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_SNIPER ) && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV( "CSE_RA3_GATEHOUSE_APPROACH_OLD" ) );
}

class RA3MoveToAttackState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoveToAttackState, "RA3MoveToAttackState" )
public:
	RA3MoveToAttackState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( !isPosition() && goalOf( this ) == nullptr )
			return STATE_FAILURE;
		if ( !isPosition() && attackMayNotChase( getMachineOwner(), goalOf( this ) ) )
			return STATE_FAILURE;
		// CustomSageEngine (rules 4, E275 12-18, TARGET_OBSTACLE: WPN-15, 7F6B40 -> 6D96F0, E1 + E2) set target as ignored obstacle for pathfinding
		if ( !isPosition() && RA3WeaponTemplate::ra3TargetObstacleOn() )
		{
			Object *obj = getMachineOwner();
			const Weapon *w = obj != nullptr ? obj->getCurrentWeapon() : nullptr;
			if ( w != nullptr && RA3WeaponTemplate::of(w->getTemplate()).isRA3IgnoreTargetAsObstacle() )
				if ( AIUpdateInterface *ai = obj->getAI() )
					ai->ignoreObstacle( goalOf( this ) );
		}
		if ( !isPosition() && getMachineOwner()->getAI() != nullptr && goesIntoGatehouse( getMachineOwner(), goalOf( this ) ) )
			getMachineOwner()->getAI()->ignoreObstacle( goalOf( this ) );	// (6D96F0)
		return enterChild();
	}
	virtual StateReturnType update() override
	{
		Object *target = isPosition() ? nullptr : goalOf( this );
		if ( !isPosition() && target == nullptr )
			return STATE_FAILURE;
		const StateReturnType result = updateChild();
		if ( isPosition() )
			return result;
		Object *obj = getMachineOwner();
		RA3WeaponStatuses::set( obj, "MATCH_TARGETS_SPEED", FALSE );
		const Weapon *weapon = obj->getCurrentWeapon();
		if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_MATCH_SPEED_GATE_OLD") ) )
		{
			const Weapon *inUse = firstInUse( obj );
			if ( inUse != nullptr && RA3WeaponTemplate::of( inUse->getTemplate() ).isRA3CanFireWhileMoving() &&
				anySlotReaches( obj, nullptr, *obj->getPosition(), target, nullptr, TRUE ) &&
				ridersReach( obj, *obj->getPosition(), target, nullptr ) && targetRunsAway( obj, target ) )
				RA3WeaponStatuses::set( obj, "MATCH_TARGETS_SPEED", TRUE );
		}
		else if ( weapon != nullptr && reachesFromHere( obj, weapon, target ) && targetRunsAway( obj, target ) )
			RA3WeaponStatuses::set( obj, "MATCH_TARGETS_SPEED", TRUE );
		// (S-E3 W-7; r28 C 28.3.4, E1: 820980 sets status 115 only when !AI vt+592) never for a circling one
		if ( RA3AIUpdateInterface::ra3CirclePathOn( obj ) )
			RA3WeaponStatuses::set( obj, "MATCH_TARGETS_SPEED", FALSE );
		return result;
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		const Bool as112 = stateOf112( CSE_LOGIC_ENV("CSE_RA3_ATTACK_LEAVE_OLD") );
		if ( as112 && isPosition() && RA3WeaponStatuses::isOn( obj, "RESET_GOAL_POSITION" ) )
		{
			releaseChild();
			RA3WeaponStatuses::set( obj, "RESET_GOAL_POSITION", FALSE );		// (7F6D30)
			return;
		}
		RA3WeaponStatuses::set( obj, "MATCH_TARGETS_SPEED", FALSE );
		RA3WeaponStatuses::set( obj, "RESET_GOAL_POSITION", FALSE );
		releaseChild();
		if ( AIUpdateInterface *ai = obj->getAI() )
		{
			if ( as112 )
			{
				if ( !isPosition() )
					ai->ignoreObstacle( nullptr );		// (803920)
				ai->destroyPath();
				ai->friend_endingMove();
				RA3AIUpdateInterface::fromAI(ai)->ra3MoveEndDropped();
				return;
			}
			if ( !isPosition() && goesIntoGatehouse( obj, goalOf( this ) ) )
				ai->ignoreObstacle( nullptr );	// (803920: 6D96F0 with 0)
			if ( !isPosition() && RA3WeaponTemplate::ra3TargetObstacleOn() )
			{
				const Weapon *w = obj->getCurrentWeapon();
				if ( ( w != nullptr && RA3WeaponTemplate::of(w->getTemplate()).isRA3IgnoreTargetAsObstacle() ) ||
					 ( goalOf( this ) != nullptr && ai->getIgnoredObstacleID() == goalOf( this )->getID() ) )
					ai->ignoreObstacle( nullptr );
			}
			ai->destroyPath();
			ai->friend_endingMove();
			RA3AIUpdateInterface::fromAI(ai)->ra3MoveEndDropped();
		}
	}
	virtual const SageFsm::MachineDef *childDef() override
	{
		if ( isPosition() )
			return &MOVE_TO_ATTACK_POSITION_MACHINE;
		return attackApproachOff() ? &MOVE_TO_GOAL_MACHINE : &MOVE_TO_ATTACK_OBJECT_MACHINE;
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		if ( isPosition() )
		{
			child->setGoalObject( nullptr );
			child->setGoalPoint( getMachineGoalPosition(), FLT_MAX );
			// (SG2, MAYADJUST; R38A R38-01, E1: 7F6CA0's 7F6CB3 writes the child 803970's +124 0) the attack on a point walks there
			// unsnapped (ours has no pick in 803970: its 83 starts the move, its 85 is 82B930's attack path; kept for 6114D0's
			// reads to come)
			if ( mayAdjustOn() )
				child->setFlags( child->getFlags() | CHILD_NO_PICK );
			return;
		}
		Object *target = goalOf( this );
		static const Int crushesBuildings = RA3GameObjectTemplate::kindOfBit( "CRUSH_CRUSHABLE_BUILDINGS" );
		if ( mayAdjustOn() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_ATTACK_ENTER_OLD") ) &&
			RA3GameObjectTemplate::of( getMachineOwner()->getTemplate() ).hasKindOfBit( crushesBuildings ) )
			child->setFlags( child->getFlags() | CHILD_NO_PICK );		// (7F6B40: +124 0)
		if ( goesIntoGatehouse( getMachineOwner(), target ) )
		{
			const Coord3D middle = entryPointOf( target );
			child->setGoalObject( nullptr );
			child->setGoalPoint( &middle, FLT_MAX );
			recordGoal( child, middle );
			return;
		}
		child->setGoalObject( target );
		if ( target )
			child->setGoalPoint( target->getPosition(), FLT_MAX );
		if ( target )
			recordGoal( child, *target->getPosition() );
	}
private:
	Bool isPosition() const { return getDef().param == AIM_POSITION; }
};
RA3MoveToAttackState::~RA3MoveToAttackState() { }

/// 111 / 2040 UnitAIFindReplacementState (enter 8202C0, update 6018F0: failure; atk20.c E1): 4DEBA0 (the game logic's
/// replacement of the machine's old goal id, +40) -> none: failure; else the machine's goal object it (vt+60) and the
/// AI's target (717480), success. 4DEBA0 is a map at GameLogic+104, the old id -> the new; 4EE210 alone writes it, for 7D8FA0, the swap of a
/// ReplaceSelf special ability (E1): who attacks a construction yard goes on with the vehicle it packs into, and the other way round
/// (RA3GameLogic::noteReplaced), if it is aiming (91: its update goes on without a target, then 80DB20 -> 2040). One still on its way stops: the swap is
/// made in the ability's phase, 2 (880710), after every AI's, 0, and the old one is gone by the next frame (619BD0, 4E2F60), so 1's update fails
/// (820980: -2) before its row to 111 is asked (6039A0, 6016A0; E1 + E2). One that died has none: failure. CSE_RA3_TARGET_REPLACED_OLD=1: there is never one.
/// CSE_RA3_ATTACK_REPLACE_OLD=1: the AI's victim (F3-1)
class RA3FindReplacementState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FindReplacementState, "RA3FindReplacementState" )
public:
	RA3FindReplacementState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( !attackReplaceOld() )
		{
			const RA3GameLogic *logic = RA3GameLogic::get();
			Object *now = logic != nullptr && stateOf112( CSE_LOGIC_ENV("CSE_RA3_TARGET_REPLACED_OLD") )
				? TheGameLogic->findObjectByID( logic->replacementOf( SageStateKernel::goalObjectID( *getMachine() ) ) ) : nullptr;
			if ( now == nullptr )
				return STATE_FAILURE;
			getMachine()->setGoalObject( now );
			setAttackTarget( getMachineOwner(), now, FALSE );
			return STATE_SUCCESS;
		}
		Object *next = ai ? ai->getCurrentVictim() : nullptr;
		if ( next == nullptr || next == getMachineGoalObject() || next->isEffectivelyDead() )
			return STATE_FAILURE;
		getMachine()->setGoalObject( next );
		setAttackTarget( getMachineOwner(), next, FALSE );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_FAILURE; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3FindReplacementState::~RA3FindReplacementState() { }

State *makeAimFire( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3AimFireState)( machine, def ); }
State *makeMoveToAttack( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3MoveToAttackState)( machine, def ); }
State *makeFindReplacement( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3FindReplacementState)( machine, def ); }

/// 81FCC0 AttackObjectStateMachine (state_defs_r20.tsv, E1; the original's order: 91 the default, 7F4930's
/// setState(+104))
const SageFsm::StateDef ATTACK_OBJECT_ROWS[] =
{
	{ 91,   "UnitAIAimFireAtObjectState",    &makeAimFire,         AIM_OBJECT, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE,
		ATTACK_AIM_CONDS, 4, nullptr, 0 },
	{ 1,    "UnitAIMoveToAttackObjectState", &makeMoveToAttack,    AIM_OBJECT, 91, EXIT_MACHINE_WITH_FAILURE,
		ATTACK_MOVE_CONDS, 4, &MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
	{ 8,    "UnitAIBusyState",               &makeBusy,            0, EXIT_MACHINE_WITH_FAILURE, EXIT_MACHINE_WITH_FAILURE,
		ATTACK_BUSY_CONDS, 1, nullptr, 0 },
	{ 111,  "UnitAIFindReplacementState",    &makeFindReplacement, 0, 91, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2040, "UnitAIFindReplacementState",    &makeFindReplacement, 0, 91, 8, nullptr, 0, nullptr, 0 },
	{ 86,   "UnitAIMoveToGoalState",         &makeMoveToGoal,      0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE,
		nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::MachineDef ATTACK_OBJECT_MACHINE =
{
	"AttackObjectStateMachine", 0x81FCC0, ATTACK_OBJECT_ROWS,
	(UnsignedShort)( sizeof(ATTACK_OBJECT_ROWS) / sizeof(ATTACK_OBJECT_ROWS[0]) )
};

/// 8203C0 ForceAttackObjectStateMachine (state_defs_r20.tsv, E1; 91 the default; no replacement, no relationship test)
const SageFsm::StateDef FORCE_ATTACK_OBJECT_ROWS[] =
{
	{ 91, "UnitAIAimFireAtObjectState",    &makeAimFire,      AIM_FORCE_OBJECT, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE,
		FORCE_ATTACK_AIM_CONDS, 3, nullptr, 0 },
	{ 1,  "UnitAIMoveToAttackObjectState", &makeMoveToAttack, AIM_FORCE_OBJECT, 91, EXIT_MACHINE_WITH_FAILURE,
		FORCE_ATTACK_MOVE_CONDS, 3, &MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
};
const SageFsm::MachineDef FORCE_ATTACK_OBJECT_MACHINE =
{
	"ForceAttackObjectStateMachine", 0x8203C0, FORCE_ATTACK_OBJECT_ROWS,
	(UnsignedShort)( sizeof(FORCE_ATTACK_OBJECT_ROWS) / sizeof(FORCE_ATTACK_OBJECT_ROWS[0]) )
};

/// 8233C0 AttackPositionStateMachine (inline in the main machine's vt+0x58; round 11 b1 state_defs.tsv, E2: 92 the
/// default; 1's success 92)
/// (8233C0, E1: its 1 is added with no conditions; 7F22B0 is its 92's alone) CSE_RA3_POINT_APPROACH_COND_OLD=1: asked on the way there too
static Bool attackPositionMoveNotAllowed( State *state, Int arg )
{
	return !stateOf112( CSE_LOGIC_ENV("CSE_RA3_POINT_APPROACH_COND_OLD") ) && attackPositionNotAllowed( state, arg );
}
const SageFsm::CondDef ATTACK_POSITION_MOVE_CONDS[] =
{
	{ &attackPositionMoveNotAllowed, (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "may not attack, before 1.12's rows" },
};
const SageFsm::StateDef ATTACK_POSITION_ROWS[] =
{
	{ 92, "UnitAIAimFireAtPositionState",    &makeAimFire,      AIM_POSITION, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE,
		ATTACK_POSITION_AIM_CONDS, (UnsignedByte)( sizeof(ATTACK_POSITION_AIM_CONDS) / sizeof(ATTACK_POSITION_AIM_CONDS[0]) ), nullptr, 0 },
	{ 1,  "UnitAIMoveToAttackPositionState", &makeMoveToAttack, AIM_POSITION, 92, EXIT_MACHINE_WITH_FAILURE,
		ATTACK_POSITION_MOVE_CONDS, 1, &MOVE_TO_ATTACK_POSITION_MACHINE, 0 },
};
const SageFsm::MachineDef ATTACK_POSITION_MACHINE =
{
	"AttackPositionStateMachine", 0x8233C0, ATTACK_POSITION_ROWS,
	(UnsignedShort)( sizeof(ATTACK_POSITION_ROWS) / sizeof(ATTACK_POSITION_ROWS[0]) )
};

/// the main machine's factories of the attack children: its vtable's +0x50 / +0x54 / +0x58 (IDA round 20 20.5.1,
/// builder_hosts.tsv, E1; reached from the root states' factories 7EE700 / 7EEC70 / 7EE730 through 6D91D0 / 6D91E0 /
/// 6D91F0, E2): 823360 -> 81FCC0, 823390 -> 8203C0, 8233C0 (inline) in modes 0 / 3 / 5 / 6 / 7 / 8 / 9 / 10 / 12. The
/// helicopters' (1 / 2 / 13: 81E420, 81E720, 8274F0), the jets' (4 / 14: 81E0B0 / 81E120 by the target, 81E180) and the
/// dive bombers' (15: 8118F0) come with F10: aircraftAttackChild (the jets' by the target: airborne or not, 81E0B0 /
/// 81E120, E1; ours Object::isAirborneTarget)
/// (Round 27 D 27.6.4, E1) mode 0's AIAttackState (7FC550: 816990's 9 / 12 / 48 / 49; ours Generals' states there) builds
/// its child by its +0x4C (824730): 9 823180, 1 807810, 2 8073E0, 6 8075E0, 5 8165D0, 8 807BB0
/// AttackFireWhileChargingMachine, 0 the AI's vt+496, 4 807C10, 7 807E30, else (3) the default. Its enter (824A30) always
/// writes it (9 when the AI's vt+432, 5 in state 39, 6 / 7 for a HORDE, else 4 / 3) and only xfer (824950) else: 1 / 2 /
/// 8 / 0 are never reached but from a save. The charge is its own state, AIChargeTargetState (C56658: its enter 834FF0
/// clears +76, copies the target point to +32 and moves), not +0x4C = 8; which machine's rows enter it: round 28
enum { ATTACK_OBJECT_SLOT = 0, FORCE_ATTACK_SLOT, ATTACK_POSITION_SLOT };
const SageFsm::MachineDef *aircraftAttackChild( Int mode, Int slot, const Object *target );	// (F10, below)
const SageFsm::MachineDef *attackChild( Int mode, Int slot, const Object *target = nullptr )
{
	switch ( mode )
	{
		case 0: case 3: case 5: case 6: case 7: case 8: case 9: case 10: case 12:
			return slot == ATTACK_OBJECT_SLOT ? &ATTACK_OBJECT_MACHINE
				: slot == FORCE_ATTACK_SLOT ? &FORCE_ATTACK_OBJECT_MACHINE : &ATTACK_POSITION_MACHINE;
		case 1: case 2: case 4: case 13: case 14: case 15: case 16:
			return aircraftNative( mode ) ? aircraftAttackChild( mode, slot, target ) : nullptr;
		default:
			return nullptr;
	}
}

/// the end of an attack root: what the original's cleanups do (7F49C0 / 7F6090 / 801B30: 717480(owner, 0), the AI's
/// target none; 6D3E20 -> vt+4(0) / 6DDBF0(owner, 0): ours the turrets' targets none, as AIAttackState::onExit; 745470
/// not known) and ours (as AIAttackState::onExit): the engine's IS_ATTACKING off, the weapons' firing poses and
/// firing loops end (R5.12). F3-3 (IDA round 22 A 22.2.3 / change 14, tgt22.c E1): 7F49C0 clears the AI's target and
/// every turret always, whatever ends the root (an order too): this does (F3-1 had it: no switch). aiDoCommand
/// (787500) also clears them before any order not from the AI (source 2): not ours (AIUpdate's command path); the
/// root's enter writes the goal for such an order (RA3UnitAttackObjectState), as order10 does after it
void endAttack( Object *obj, Bool atObject )
{
	// CustomSageEngine (rules 4, E148 12-05, 4C: 72AD40 from the attack object / force attack object states' exits) an assist ends with
	// its attack root (assistEndsHere). CSE_RA3_ATTACK_ASSIST_OLD=1: nothing (assistStop)
	assistEndsHere( obj, atObject );
	if ( AIUpdateInterface *ai = obj->getAI() )
	{
		ai->setCurrentVictim( nullptr );
		for ( Int i = 0; i < MAX_TURRETS; ++i )
			ai->setTurretTargetObject( (WhichTurretType)i, nullptr, FALSE );
		if ( TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() )
		{
			const char *stopOld = CSE_LOGIC_ENV( "CSE_RA3_DEFENSE_STOP_CLEAR_OLD" );
			if ( !( stopOld != nullptr && stopOld[0] == '1' ) )
			{
				RA3AIUpdateInterface::fromAI(ai)->ra3SetSlotTurretTargets( nullptr, FALSE );
				RA3AIUpdateInterface::fromAI(ai)->ra3SetSlotTurretTargetPositions( nullptr );
			}
		}
	}
	obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_ATTACKING ) );
	RA3ObjectExtension::clearWeaponFiringConditions(obj);
	RA3WeaponSounds::stop( obj );
}

/// CustomSageEngine (rules 4, A1; IDA round 38 B R38-07 #48, E1 + E2: 811E40's 10 is C548C0, whose vt+0x50 7EE700 asks 6D91D0, that
/// is the root machine's (AI+0x3C) vt+0x50: for the jets 81E0B0 (.rdata C56B50 / C56CD0), by the target's +128 bit 7
/// AIRBORNE_TARGET 812120, else 811FC0: r27 w27.c 10950-10977, E1) the jets' 33 child's 10 (its row's child 811FC0, F4's
/// goal type 0) takes its child from the root's factory, as the roots' 10 do: aircraftAttackChild (the root's mode, the
/// attack slot, the victim goalOf gives it; mode 15's root: 8118F0, as 6D91D0's chain gives). Chosen as the 10 is
/// entered (7F4930: the victim going up or down later changes nothing). Only in a rules-4 game
/// (RA3Pathfinder::ra3Rules4Game); CSE_RA3_AIR_ATTACK_CHILD_OLD=1: the row's 811FC0 always, as before
extern const SageFsm::MachineDef JET_ATTACK_STATIC_MACHINE;
Bool airAttackChildOld()
{
	return !RA3Pathfinder::ra3Rules4Game() ||
		( CSE_LOGIC_ENV("CSE_RA3_AIR_ATTACK_CHILD_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_ATTACK_CHILD_OLD")[0] == '1' );
}

/// CustomSageEngine (rules 4, E251 12-14, the fourth cycle's no. 1 ATTACK_MC64: R51-20 = R51B-73, r51_result_B-cont2 16: 727690, called by 7F4930 (10's
/// enter; 11's 7F6040 jumps into it) and 81FB00, puts the model condition 64 ATTACKING on (727693-72769D), 65 for a STRUCTURE target, status
/// 135 for a garrisoned one; 745470, called by 7F49C0 / 7F6090 (10's / 11's exits), takes them off, E2) a Red Alert 3 game of rules 4:
/// RA3UnitAttackObjectState (10 / 11, the nested 10) puts them on at its enter, off at its exit (attackLooksOn, attackLooksOff). 81FB00's (the
/// blocking wall's: RA3WallGapState) are not put on. CSE_RA3_ATTACK_MC64_OLD=1: none, as before
static Bool ra3AttackMc64On()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_MC64_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (727690, 801AA0, E1) ATTACKING_STRUCTURE, ATTACKING_POSITION and status ATTACKING_GARRISONED_STRUCTURE. CSE_RA3_ATTACK_LOOKS_OLD=1: ATTACKING alone
static Bool attackLooksNew() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_ATTACK_LOOKS_OLD") ); }
static void attackLooksOn( Object *obj, const Object *target )
{
	if ( !ra3AttackMc64On() )
		return;
	obj->setModelConditionState( MODELCONDITION_ATTACKING );
	if ( !attackLooksNew() || target == nullptr || !target->isKindOf( KINDOF_STRUCTURE ) )
		return;
	obj->setModelConditionState( MODELCONDITION_ATTACKING_STRUCTURE );
	if ( RA3WeaponStatuses::isOn( target, "GARRISONED" ) )
		RA3WeaponStatuses::set( obj, "ATTACKING_GARRISONED_STRUCTURE", TRUE );
}
/// (745470)
static void attackLooksOff( Object *obj )
{
	if ( !ra3AttackMc64On() )
		return;
	obj->clearModelConditionState( MODELCONDITION_ATTACKING );
	if ( !attackLooksNew() )
		return;
	obj->clearModelConditionState( MODELCONDITION_ATTACKING_STRUCTURE );
	RA3WeaponStatuses::set( obj, "ATTACKING_GARRISONED_STRUCTURE", FALSE );
}

/// 10 UnitAIAttackObjectState (C548C0) / 11 UnitAIForceAttackObjectState (C54FD8) (mode 7, 810BD0: success and failure
/// 0; atk20.c / fair.c E1, the factories E2). 11's enter 7F6040 first: status 142 (FORCE_ATTACKING) on and, when the
/// AI's command is not its own (vt+648 != 2: ours getLastCommandSource, CMD_FROM_AI 2), the AI's target the goal
/// (717480). Then 7F4930: the relationship (Id_compare220) kept (+40), the child from the main machine's factory
/// (attackChild) gets it (+128), its goal type 1 (+36 of 10 / 11, E2) and so the goal object (vt+60), the goal's
/// position with no angle (Goal_setPoint), the looks (727690: attackLooksOn), the target's body told the attacker's id (+828 vt+40:
/// ra3ForgetHitsOf), and starts (setState(+104)). The update runs the child (7F49B0), then ours: the weapon set's test (weaponSetFire, F3 old way 3: the
/// AI's target the child's goal). The cleanup (7F49C0;
/// 7F6090: 142 off first): endAttack, the child goes. Ours too: no goal object (the original has always one) ->
/// failure; the weapon for the target (Generals' choice: the original's weapon set chooses) and the engine's
/// IS_ATTACKING, as AIAttackState::onEnter. CSE_RA3_ATTACK_OLD=1: the rows neutral (buildUnitRoot). F3-3 (IDA round 22
/// A 22.2.1 / change 13, tgt22.c E1): neither 7F4930 nor aiDoCommand (787500) nor order10 (76E690) writes the AI's
/// target for an order from the AI itself (source 2); for any other aiDoCommand clears it and order10 writes the goal
/// (717480) before 10 begins. Ours at the enter: an order not from the AI -> the AI's target the goal (10; 11's 7F6040
/// has done so); from the AI -> only when it has none (before RA3TargetRecord, 837E90). Not with
/// CSE_RA3_ATTACK_FIRE_OFF=1; CSE_RA3_ATTACK_VICTIM_OLD=1: not (the update writes it each frame, F3-1)
class RA3UnitAttackObjectState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitAttackObjectState, "RA3UnitAttackObjectState" )
public:
	RA3UnitAttackObjectState( StateMachine *machine, const SageFsm::StateDef &def, Int goalType = 1 ) : SageState( machine, def ),
		m_relationship( 0 ), m_goalType( goalType ) { }
	virtual StateReturnType onEnter() override
	{
		m_letGo = FALSE;
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		// (F4) a nested 10 (goal type 0: attack-move's, guard's): 6112F0 on its machine, the owner's current victim
		Object *target = m_goalType == 1 ? getMachineGoalObject() : goalOf( this );
		if ( getenv( "CSE_DIAG_ATK" ) ) fprintf( stderr, "[adiag] f%u %u 10 enter mode %d goalType %d target %u child %p state %u\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), (int)static_cast<SageMachine *>( getMachine() )->getMode(), (int)m_goalType, target ? (unsigned)target->getID() : 0u, (const void *)childDef(), (unsigned)getID() ); // DIAGA
		if ( ai == nullptr || target == nullptr || childDef() == nullptr )
			return STATE_FAILURE;
		if ( isForce() )
		{
			RA3WeaponStatuses::set( obj, "FORCE_ATTACKING", TRUE );
			if ( ai->getLastCommandSource() != CMD_FROM_AI )
				setAttackTarget( obj, target, TRUE );
		}
		if ( !attackVictimOld() && !attackFireOff() )
		{
			const Bool fromAI = ai->getLastCommandSource() == CMD_FROM_AI || ( m_goalType != 1 && RA3TargetRecord::pickStays() );
			if ( fromAI ? ai->getCurrentVictim() == nullptr : !isForce() )
				setAttackTarget( obj, target, isForce() );
		}
		m_relationship = (Int)obj->getRelationship( target );
		if ( RA3ActiveBody *body = RA3ActiveBody::ra3Of( target ) )
			body->ra3ForgetHitsOf( obj->getID() );	// (7F4930)
		obj->chooseBestWeaponForTarget( target, PREFER_MOST_DAMAGE, ai->getLastCommandSource() );
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_ATTACKING ) );
		attackLooksOn( obj, target );		// (727690 in 7F4930)
		return enterChild();
	}
	virtual StateReturnType update() override
	{
		// A part of a broken bridge is UNATTACKABLE (AttributeModifier_BridgeImmortalDeath): the target record lets go of it (7FE650, 837E90), the
		// state goes on, for 7F49B0 is the child's update alone and no row of 81FCC0 or 8203C0 asks for that status (E1 + E2; 80CBB0, which does and
		// fails, is AIAttackState's, mode 0's). Nothing shoots at it any more, not when the bridge is whole again either (test15, E3: 649).
		// CSE_RA3_BRIDGE_ATTACK_STAYS_OLD=1: the attack ends. CSE_RA3_ATTACK_BRIDGE_DROP_OLD=1: it is shot at all the same
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		Object *target = m_goalType == 1 ? getMachineGoalObject() : goalOf( this );
		if ( target != nullptr && RA3BridgeBuilderBehavior::takesNoDamage( target ) &&
				!( CSE_LOGIC_ENV("CSE_RA3_ATTACK_BRIDGE_DROP_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_BRIDGE_DROP_OLD")[0] == '1' ) )
		{
			if ( ai == nullptr || !stateOf112( CSE_LOGIC_ENV("CSE_RA3_BRIDGE_ATTACK_STAYS_OLD") ) )
				return STATE_FAILURE;
			m_letGo = m_goalType == 1;
			if ( ai->getCurrentVictim() == target )
				setAttackTarget( obj, nullptr, FALSE );
		}
		const StateReturnType result = updateChild();
		SageChildMachine *child = getChild();
		if ( child != nullptr && !m_letGo )
			weaponSetFire( obj, child->goalObject(), nullptr, isForce() );
		else if ( child != nullptr )
		{
			// (759DF0) its weapons go by the record: whom that picks meanwhile
			Object *other = ai != nullptr ? ai->getCurrentVictim() : nullptr;
			if ( other != nullptr && other != target )
				weaponSetFire( obj, other, nullptr, FALSE );
		}
		return result;
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		if ( isForce() )
			RA3WeaponStatuses::set( obj, "FORCE_ATTACKING", FALSE );
		attackLooksOff( obj );		// (745470 in 7F49C0 / 7F6090)
		endAttack( obj, TRUE );
		releaseChild();
	}
	virtual const SageFsm::MachineDef *childDef() override
	{
		// CustomSageEngine (rules 4, A1) the jets' 33 child's 10 (its row's 811FC0): the root's factory, by the victim (airAttackChildOld)
		if ( m_goalType != 1 && SageState::childDef() == &JET_ATTACK_STATIC_MACHINE && !airAttackChildOld() )
		{
			AIUpdateInterface *ai = getMachineOwner()->getAI();
			const SageMachine *root = ai != nullptr ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
			if ( root != nullptr )
				return aircraftAttackChild( root->getMode(), ATTACK_OBJECT_SLOT, goalOf( this ) );
		}
		// (F4) a nested 10: its row's child (only in UNIT_ROOT's machines, modes 3 / 7: 81FCC0); its machine is not the root
		if ( m_goalType != 1 )
			return SageState::childDef();
		// (7F4930 asks the owner's root, vt+80 / vt+84, whatever machine it is in itself: 22's 10)
		const SageMachine *root = dynamic_cast<const SageMachine *>( getMachine() );
		if ( root == nullptr )
			root = dynamic_cast<const SageMachine *>( getMachineOwner()->getAI()->getRootStateMachine() );
		if ( root == nullptr )
			return nullptr;
		return attackChild( root->getMode(), isForce() ? FORCE_ATTACK_SLOT : ATTACK_OBJECT_SLOT,
			getMachineGoalObject() );
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		// (F4) 7F4930: the factory gets the state's +36 as the child's goal type, and only with 1 the goal object (vt+60)
		Object *target = m_goalType == 1 ? getMachineGoalObject() : goalOf( this );
		child->setGoalType( m_goalType );
		child->setRelationship( m_relationship );
		if ( m_goalType == 1 )
			child->setGoalObject( target );
		if ( target )
			child->setGoalPoint( target->getPosition(), FLT_MAX );
	}
	virtual void crc( Xfer *xfer ) override { }
	/** Xfer Method
		* Version Info
		* 1: Initial version: SageState's (the child), then the relationship
		* 2: whether its target was let go of
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		// (the CRC goes through here: with the old switch as version 1)
		XferVersion currentVersion = xfer->getXferMode() == XFER_LOAD || stateOf112( CSE_LOGIC_ENV("CSE_RA3_BRIDGE_ATTACK_STAYS_OLD") ) ? 2 : 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		SageState::xfer( xfer );
		xfer->xferInt( &m_relationship );
		if ( version >= 2 )
			xfer->xferBool( &m_letGo );
	}
	virtual void loadPostProcess() override { }
private:
	Bool isForce() const { return getDef().param == AI_FORCE_ATTACK_OBJECT; }
	Int m_relationship;		///< the original's +40: the target's relationship as the attack began
	Int m_goalType;				///< (F4) the original's +36: 1 the roots' 10 / 11; 0 a nested 10 (attack-move's, guard's)
	Bool m_letGo = FALSE;		///< (837E90) the record has let go of its target for good
};
RA3UnitAttackObjectState::~RA3UnitAttackObjectState() { }

/// 9 UnitAIAttackPositionState (C54930; enter 801AA0, cleanup 801B30, atk20.c E1; update 7F49B0): the child from the
/// main machine's vt+0x58 (8233C0) gets the root's point with no angle (Goal_setPoint) and starts; the model conditions
/// 64 ATTACKING and 66 ATTACKING_POSITION on. The
/// cleanup: both off, 6DDBF0(owner, 0) and endAttack, the child goes. Ours too: IS_ATTACKING (endAttack's other half);
/// after the child's update the weapon set's test at the point (weaponSetFire; not with CSE_RA3_ATTACK_AIMPOS_OFF=1)
class RA3UnitAttackPositionState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitAttackPositionState, "RA3UnitAttackPositionState" )
public:
	RA3UnitAttackPositionState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		if ( obj->getAI() == nullptr || childDef() == nullptr )
			return STATE_FAILURE;
		obj->setModelConditionState( MODELCONDITION_ATTACKING );
		if ( attackLooksNew() )
			obj->setModelConditionState( MODELCONDITION_ATTACKING_POSITION );
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IS_ATTACKING ) );
		return enterChild();
	}
	virtual StateReturnType update() override
	{
		const StateReturnType result = updateChild();
		if ( !attackAimPositionOff() )
			weaponSetFire( getMachineOwner(), nullptr, getMachineGoalPosition(), FALSE );
		return result;
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		obj->clearModelConditionState( MODELCONDITION_ATTACKING );
		if ( attackLooksNew() )
			obj->clearModelConditionState( MODELCONDITION_ATTACKING_POSITION );
		endAttack( obj, FALSE );
		releaseChild();
	}
	virtual const SageFsm::MachineDef *childDef() override
	{
		return attackChild( static_cast<SageMachine *>( getMachine() )->getMode(), ATTACK_POSITION_SLOT );
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		child->setGoalObject( nullptr );
		child->setGoalPoint( getMachineGoalPosition(), FLT_MAX );
	}
};
RA3UnitAttackPositionState::~RA3UnitAttackPositionState() { }

State *makeAttackObject( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitAttackObjectState)( machine, def ); }
/// (F4) a nested 10: UnitAIAttackObjectState with +36 0 (813280, 813190, 813070, 8370C0, 802BC0: their constructors, E1)
State *makeAttackVictim( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitAttackObjectState)( machine, def, 0 ); }
State *makeAttackPosition( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitAttackPositionState)( machine, def ); }

//-------------------------------------------------------------------------------------------------
// (rules 4, F2 part 2) the paths (IDA round 18 b1234 fsm_child.c, E1; state_defs_r18.tsv, 18.5, 18.5.3): 6
// UnitAIFollowPathState and 7 AIFollowExitProductionPathState with their child 8026D0 FollowPathStateMachine, 2 / 3
// UnitAIFollowWaypointPath(AsTeam)State with 802830 FollowWaypointPathStateMachine, 4 / 5
// UnitAIFollowWaypointPathExactState with 802830's Exact rows. 86 is 803CB0's (RA3MoveToGoalOnPathState). The machines'
// own fields (+128 the point or the waypoint, +136 / +140 the offset, the virtual +80) are SageChildMachine's cursor,
// offset and flags
//-------------------------------------------------------------------------------------------------

/// 7EEBC0 / 7F5740: one of a waypoint's links at random (600A80 Rand_rangeInt(0, n - 1): the logic stream, no draw with
/// one link (lo >= hi); ours GameLogicRandomValue, which draws even then (RETAIL_COMPATIBLE_CRC), so only with more than
/// one); none with no links, or past the eighth
const Waypoint *randomLink( const Waypoint *way )
{
	const Int n = way ? way->getNumLinks() : 0;
	if ( n <= 0 )
		return nullptr;
	const Int k = n > 1 ? GameLogicRandomValue( 0, n - 1 ) : 0;
	return k > 7 ? nullptr : way->getLink( k );
}

/// the machine's waypoint (+128; the cursor holds its ID, -1: none)
const Waypoint *cursorWaypoint( const SageChildMachine *machine )
{
	return machine->getCursor() < 0 ? nullptr : TheTerrainLogic->getWaypointByID( (UnsignedInt)machine->getCursor() );
}

/// (7D9F10: 74AD30 with 0x6F, E1) status 111 EXECUTING_STORED_COMMAND is on while the order that had to wait is carried out
/// (RA3AIUpdateInterface::ra3RunKept): a path begins then where the unit is on it. CSE_RA3_PATH_RESUME_OLD=1: at its first point
static Bool storedOrderRuns( const Object *obj )
{
	return stateOf112( CSE_LOGIC_ENV("CSE_RA3_PATH_RESUME_OLD") ) && RA3WeaponStatuses::isOn( obj, "EXECUTING_STORED_COMMAND" );
}
/// (7F5AC0) the point to begin with: the first; for an order that had to wait, the first within 3.2 of it or the one ahead of it where it stands
/// between two, else the last
static Int pathStart( const Object *obj, AIUpdateInterface *ai )
{
	if ( ai == nullptr || !storedOrderRuns( obj ) )
		return 0;
	Int last = -1;
	while ( ai->friend_getGoalPathPosition( last + 1 ) != nullptr )
		++last;
	const Coord3D *at = obj->getPosition();
	for ( Int i = 0; i < last; ++i )
	{
		const Coord3D *p = ai->friend_getGoalPathPosition( i ), *next = ai->friend_getGoalPathPosition( i + 1 );
		const Real dx = p->x - at->x, dy = p->y - at->y;
		if ( dx * dx + dy * dy < 10.0f )
			return i;
		if ( ( next->x - at->x ) * dx + ( next->y - at->y ) * dy < 0.0f )
			return i + 1;
	}
	return last < 0 ? 0 : last;
}
/// (7F5D90) the same for a way of the map's. The next one is the next of all the map's (+28, the list 85B8F0 goes through), not the one it
/// leads to: the original's own
static const Waypoint *wayStart( const Object *obj, const Waypoint *way )
{
	if ( way == nullptr || !storedOrderRuns( obj ) )
		return way;
	const Coord3D *at = obj->getPosition();
	while ( const Waypoint *next = way->getNext() )
	{
		const Real dx = way->getLocation()->x - at->x, dy = way->getLocation()->y - at->y;
		if ( 400.0f > dx * dx + dy * dy )
			return way;
		if ( ( next->getLocation()->x - at->x ) * dx + ( next->getLocation()->y - at->y ) * dy < 0.0f )
			return next;
		way = next;
	}
	return way;
}

/// a team's way (2, and 4 / 5: one class, C54F58). (7F5F10, 7F5F50, E1) the machine is a team's only once its first state has begun; (7F5E30) the
/// way is the order's, the team's own is not touched as it begins; 5 keeps its place in the team too (820360). CSE_RA3_WAYPATH_TEAM_OLD=1: from the
/// start, the team's way set and taken when none was given, 5 on its own, the way's points as they are
static Bool wayTeamNew() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_WAYPATH_TEAM_OLD") ); }
/// its first state has not begun yet (the speed, 820360's vt+68, is the team's already)
static const UnsignedInt CHILD_TEAM_LATER = 64;
static Bool teamsWay( const SageChildMachine *machine )
{
	return ( machine->getFlags() & ( SageChildMachine::CHILD_AS_TEAM | CHILD_TEAM_LATER ) ) == SageChildMachine::CHILD_AS_TEAM;
}
/// (820F20) its place by the point: turned (805040) by the way from the point to where it is for one in a formation; if that is on the map, the
/// nearest it may go to (691120)
static void placeByWay( Object *obj, AIUpdateInterface *ai, Coord2D offset, Coord3D *goal )
{
	if ( obj->getFormationID() != NO_FORMATION_ID )
	{
		Real x = obj->getPosition()->x - goal->x, y = obj->getPosition()->y - goal->y;
		const Real length2 = x * x + y * y;
		if ( length2 > 0.0001f )
		{
			const Real k = 1.0f / sqrtf( length2 );
			x *= k;
			y *= k;
			const Coord2D was = offset;
			offset.x = was.x * x - was.y * y;
			offset.y = was.x * y + was.y * x;
		}
	}
	goal->x += offset.x;
	goal->y += offset.y;
	RA3Pathfinder *grid = RA3Pathfinder::get();
	const Int layer = (Int)obj->getLayer() >= 2 ? (Int)obj->getLayer() : 1;
	if ( grid == nullptr || !grid->ra3Spot20Cells() || goal->x < 0.0f || goal->y < 0.0f ||
		grid->ra3CellL( layer, (Int)( goal->x * 0.05f ), (Int)( goal->y * 0.05f ) ) == nullptr )
		return;
	Coord3D nearest = *goal;
	if ( grid->adjustGoalNearestRA3( obj, ai->getPathfindLocoProps(), &nearest ) )
		*goal = nearest;
}

/// 83 UnitAIStartPathMoveState (8026D0's; enter 820E60, fsm_child.c 5123-5150, E1; update 7EF2A0: success; cleanup
/// 5B8550): the machine's point (+128) of the root's path (614BA0 gave it the root machine's +88; ours: the AI's goal
/// path); none: failure (to 9998, the path done). The way on past it (AI392, 6D9B50): to the next point, +80 when there
/// is one after that (Generals' AIFollowPathState: 4 cells); the point the machine's goal (no angle: FLT_MAX), then 83's
/// own (820DB0). Ours also the AI's goal-path index (Generals': what AI+484 holds, 7F5C30 sets it to -1)
class RA3StartPathMoveState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StartPathMoveState, "RA3StartPathMoveState" )
public:
	RA3StartPathMoveState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai == nullptr )
			return STATE_FAILURE;
		SageChildMachine *machine = childOf( this );
		const Int i = machine->getCursor();
		const Coord3D *p = ai->friend_getGoalPathPosition( i );
		if ( p == nullptr )
			return STATE_FAILURE;
		Real extra = 0.0f;
		if ( const Coord3D *next = ai->friend_getGoalPathPosition( i + 1 ) )
		{
			const Real dx = next->x - p->x;
			const Real dy = next->y - p->y;
			extra = (Real)sqrt( dx * dx + dy * dy );
			if ( ai->friend_getGoalPathPosition( i + 2 ) )
				extra += 80.0f;
		}
		ai->setPathExtraDistance( extra );
		ai->friend_setCurrentGoalPathIndex( i );
		machine->setGoalPosition( p );
		return startMove( this );
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3StartPathMoveState::~RA3StartPathMoveState() { }

/// 84 UnitAIEndPathMoveState (8026D0's; enter 7EEA70, fsm_child.c 5161-5168, E1; update 7EF2A0): the next point (+128
/// one on); success (back to 83). With the machine's virtual +76 (the exit production path's, 813670: C59F90) nothing is ignored any more (AI+384,
/// the factory), with its +80 (the same machine's) 746B00: ra3ExitLegEnded
class RA3EndPathMoveState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EndPathMoveState, "RA3EndPathMoveState" )
public:
	RA3EndPathMoveState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		SageChildMachine *machine = childOf( this );
		machine->setCursor( machine->getCursor() + 1 );
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai && ( machine->getFlags() & SageChildMachine::CHILD_EXIT_PRODUCTION ) )
			ai->ignoreObstacleID( INVALID_ID );
		// CustomSageEngine (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1; R52TA-1, r52_result_TA 2: 7EEA70 -> 746B00 at each leg's
		// end: status 93 off, AI+0x43C 0, the ignored obstacle 0, E2; t52a, E3: 1169 15681 -> 15703, 1171 15842 -> 15864, 1172 16213 ->
		// 16235, 1167 15302 -> 15330) the first leg's end is the end of "leaving the factory": 93 off here (ra3ExitLegEnded), the
		// command kept meanwhile at the next AI update, before the machine; this update goes on to 83 and the second leg (the
		// original's too: a step toward the rally point in the frame 93 goes). 746B00 itself is this (the comment above: "not known").
		// CSE_RA3_EXIT_LEG1_OLD=1: 93 to the end of 7, as before
		if ( ai && ( machine->getFlags() & SageChildMachine::CHILD_EXIT_PRODUCTION ) )
			RA3AIUpdateInterface::fromAI(ai)->ra3ExitLegEnded();
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3EndPathMoveState::~RA3EndPathMoveState() { }

/// 83 UnitAIStartWaypointPathMoveState (802830's; enter 820F20, fsm_child.c 3717-3810, E1; update 7EF2A0): the machine's
/// waypoint (+128); none: failure (to 9998). As a team (the machine's virtual +80) the team's current waypoint (the
/// object's +1044, +48) instead when it has one; the way on (AI392): to one of its links (7EEBC0: at random, see
/// randomLink), +80 when that one has links too; the goal the waypoint plus the machine's offset (+136 / +140), no
/// angle; then 83's own (820DB0). The offset turned for one in a formation, the nearest place it may go to: placeByWay
class RA3StartWaypointPathMoveState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StartWaypointPathMoveState, "RA3StartWaypointPathMoveState" )
public:
	RA3StartWaypointPathMoveState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		SageChildMachine *machine = childOf( this );
		const Waypoint *way = cursorWaypoint( machine );
		if ( ai == nullptr || way == nullptr )
			return STATE_FAILURE;
		if ( teamsWay( machine ) && obj->getTeam() )
		{
			const Waypoint *teamWay = obj->getTeam()->getCurrentWaypoint();
			if ( teamWay && teamWay != way )
			{
				way = teamWay;
				machine->setCursor( (Int)way->getID() );
			}
		}
		Coord3D goal = *way->getLocation();
		Real extra = 0.0f;
		if ( way->getNumLinks() > 0 )
		{
			if ( const Waypoint *next = randomLink( way ) )
			{
				const Real dx = next->getLocation()->x - goal.x;
				const Real dy = next->getLocation()->y - goal.y;
				extra = (Real)sqrt( dx * dx + dy * dy );
				if ( next->getNumLinks() > 0 )
					extra += 80.0f;
			}
		}
		if ( wayTeamNew() )
			placeByWay( obj, ai, machine->getOffset(), &goal );
		else
		{
			goal.x += machine->getOffset().x;
			goal.y += machine->getOffset().y;
		}
		ai->setPathExtraDistance( extra );
		machine->setGoalPosition( &goal );
		return startMove( this );
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3StartWaypointPathMoveState::~RA3StartWaypointPathMoveState() { }

/// 84 UnitAIEndWaypointPathMoveState (802830's; enter 7F5740, fsm_child.c 5010-5039, E1; update 7EF2A0): the next
/// waypoint, one of the links at random (randomLink); as a team it is the team's current waypoint too; with one:
/// failure (back to 83: the row's failure), else the AI's completed waypoint (70D230: AI+328) and success (9998)
class RA3EndWaypointPathMoveState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EndWaypointPathMoveState, "RA3EndWaypointPathMoveState" )
public:
	RA3EndWaypointPathMoveState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		SageChildMachine *machine = childOf( this );
		const Waypoint *way = cursorWaypoint( machine );
		const Waypoint *next = randomLink( way );
		machine->setCursor( next ? (Int)next->getID() : -1 );
		if ( teamsWay( machine ) && obj->getTeam() )
			obj->getTeam()->setCurrentWaypoint( next );
		if ( next )
			return STATE_FAILURE;
		if ( AIUpdateInterface *ai = obj->getAI() )
			ai->setCompletedWaypoint( way );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3EndWaypointPathMoveState::~RA3EndWaypointPathMoveState() { }

/// 85 UnitAICreatePathExactState (802830's Exact rows; enter 7F5250, E1; update 8805C0): the AI's path through the
/// waypoints from the machine's (+128) with its offset (Path_bind332: AIUpdateInterface::setPathFromWaypoint); no
/// waypoint: failure; success
class RA3CreatePathExactState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CreatePathExactState, "RA3CreatePathExactState" )
public:
	RA3CreatePathExactState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		SageChildMachine *machine = childOf( this );
		const Waypoint *way = cursorWaypoint( machine );
		if ( ai == nullptr || way == nullptr )
			return STATE_FAILURE;
		ai->setPathFromWaypoint( way, &machine->getOffset() );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3CreatePathExactState::~RA3CreatePathExactState() { }

/// 7F5C30 (6's cleanup, and 7's after its own): the AI's goal-path index (AI+484) -1, AI392 and AI+384 0, the object's
/// status 149 (IS_MOVING_TO_RALLY_POINT) cleared. Ours also: the path dropped (86's cleanup, 802FD0, has done it already; here
/// one still asked for goes too) and the locomotor's precise height off (Generals' AIFollowPathState)
void leavePath( Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr )
		return;
	ai->friend_setCurrentGoalPathIndex( -1 );
	ai->setPathExtraDistance( 0 );
	ai->destroyPath();
	// CSE_RA3_PATH_FORGETS_OLD=1: not for 6, as before (7 does it itself)
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_PATH_FORGETS_OLD") ) )
		ai->ignoreObstacleID( INVALID_ID );
	if ( RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
		loco->setUsePreciseZPos( false );
	if ( stateOf112( nullptr ) )
		RA3WeaponStatuses::set( obj, "IS_MOVING_TO_RALLY_POINT", FALSE );
}

/// (P-D PF-15 M-21; r34_results_B.md R34-19, E1 loco34.c) CSE_RA3_EXITLOCO_OLD=1: 7's locomotor sets as before (none taken)
static Bool exitLocoNew()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_EXITLOCO_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// 6 UnitAIFollowPathState (mode 7; enter 7F5BF0, fsm_child.c 1232-1245, update 7F49B0, cleanup 7F5C30, 1394-1417, E1;
/// success and failure 0) and 7 AIFollowExitProductionPathState (enter 802610, 1454-1478, cleanup 802690, 1830-1839,
/// E1). 6 builds 8026D0 (the factory 802800), gives it the root's path (614BA0) and starts it, its point the first;
/// its cleanup: the child gone, then leavePath. 7 first sets the object's status 93 (IS_LEAVING_FACTORY) and AI+1084
/// (ours: setCanPathThroughUnits, Generals' too), keeps the locomotor set and takes set 17 (7A9750), then as 6 (8026D0
/// from the factory 813670: its virtual +80 true, ours CHILD_EXIT_PRODUCTION); its cleanup: 746B00 (as
/// in 84: status 93 and AI+1084 off), the locomotor set back, then 7F5C30. The point it begins with (7F5AC0): pathStart
class RA3UnitFollowPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitFollowPathState, "RA3UnitFollowPathState" )
public:
	RA3UnitFollowPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ),
		m_keptSet( (Int)LOCOMOTORSET_INVALID ) { }
	virtual StateReturnType onEnter() override
	{
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai && exitProduction() )
			ai->setCanPathThroughUnits( TRUE );
		// CustomSageEngine (rules 4, G-17 = T22D-2 / T22C-2; R34-19 / R38-01, E1: 802610 sets status 93 IS_LEAVING_FACTORY before it
		// builds its child, 802690 (746B00) clears it; while it is on, 787500 keeps every command in its one slot and 7D9F10 runs
		// it at the first AI update with 93 off; t22d 1027 / t22c 1021, E3) 93 on first; ours keeps a command meanwhile in
		// aiDoCommand's 77 / 93 gate, a power's order in SpecialPowerModule (ra3HoldWhileLeaving). The neutral 7 (Generals'
		// AIFollowPathState: the miners' modes 9 / 10) the same (AIStates.cpp). CSE_RA3_LEAVING93_OLD=1: not
		if ( exitProduction() && RA3AIUpdateInterface::ra3Leaving93On() )
			RA3WeaponStatuses::set( getMachineOwner(), "IS_LEAVING_FACTORY", TRUE );
		// (P-D PF-15 M-21; R34-19, E1: 802610) rules 4, CSE_RA3_EXITLOCO_OLD unset: the set it has kept (state +36 = AI+544)
		// and set 17 EXITING_PRODUCTION_STRUCTURE taken (7A9750: the same one, yes; the object has none, no and -1)
		// Taken always (ra3LocomotorSetWorksHere); with CSE_RA3_EXIT_SET_ASKED_OLD=1 only where set 17 can move: ours makes the set's locomotors anew
		// (7A9750 swaps slots), and with none of them fit for the cell the unit would be left with no locomotor at all
		m_keptSet = (Int)LOCOMOTORSET_INVALID;
		if ( ai && exitProduction() && exitLocoNew() && RA3AIUpdateInterface::fromAI(ai)->ra3LocomotorSetWorksHere( LOCOMOTORSET_EXITING_PRODUCTION ) )
		{
			m_keptSet = (Int)ai->getCurLocomotorSetType();
			if ( !ai->chooseLocomotorSet( LOCOMOTORSET_EXITING_PRODUCTION ) )
				m_keptSet = (Int)LOCOMOTORSET_INVALID;
		}
		// CustomSageEngine (rules 4, F-21c corrected; R39-03 (d) / R39A-21, E3: the give-back's cmd 9 with no point puts the root in 6 and
		// it stays there till the next command, the path it had driven to its end) 6 with an empty path, a miner's (its root has no 6: in none): it stays, the
		// AI's path and the locomotor's goal as they are. Any other's child ends at once (7F5BF0, 820E60) and it is in 0. CSE_RA3_STORED_ONESLOT_OLD=1: the
		// child's 83 finds no point (success, 0), as before
		if ( ai && !exitProduction() && ai->friend_getGoalPathPosition( 0 ) == nullptr && RA3AIUpdateInterface::ra3OneSlotOn() &&
			( getMachineOwner()->isKindOf( KINDOF_HARVESTER ) || !RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_EMPTY_PATH_ALL_OLD") ) ) )
			return STATE_CONTINUE;
		return enterChild();
	}
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override
	{
		const Bool ra3Empty = getChild() == nullptr && !exitProduction() && RA3AIUpdateInterface::ra3OneSlotOn();	// (F-21c corrected: below)
		releaseChild();
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai && exitProduction() )
		{
			ai->ignoreObstacleID( INVALID_ID );
			ai->setCanPathThroughUnits( FALSE );
		}
		// (P-D PF-15 M-21; R34-19, E1: 802690) the kept set back (the one it had, not set 0); -1: none
		// Given back wherever the unit is, as there; on a cell the kept set cannot move on it would get no locomotor
		if ( ai && m_keptSet != (Int)LOCOMOTORSET_INVALID )
		{
			const LocomotorSetType back = (LocomotorSetType)m_keptSet;
			ai->chooseLocomotorSet( back == LOCOMOTORSET_NORMAL_UPGRADED ? LOCOMOTORSET_NORMAL : back );
		}
		m_keptSet = (Int)LOCOMOTORSET_INVALID;
		// CustomSageEngine (rules 4, F-21c corrected; 7F5C30 drops no path) the empty 6 (onEnter: no child) leaves the path it had as it is
		// (the next command's move takes over). CSE_RA3_STORED_ONESLOT_OLD=1: leavePath, as before
		if ( ra3Empty && ai )
		{
			ai->friend_setCurrentGoalPathIndex( -1 );
			ai->setPathExtraDistance( 0 );
			if ( RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
				loco->setUsePreciseZPos( false );
		}
		else
			leavePath( getMachineOwner() );
		// CustomSageEngine (rules 4, G-17; 802690 (746B00), E1) status 93 off; what was kept meanwhile runs at the next AI update (7D9F10:
		// t22d 1027's gun the frame after the exit flags went, t22c 1021's armour, E3). CSE_RA3_LEAVING93_OLD=1: not
		if ( exitProduction() && RA3AIUpdateInterface::ra3Leaving93On() )
		{
			RA3WeaponStatuses::set( getMachineOwner(), "IS_LEAVING_FACTORY", FALSE );
			if ( ai )
				RA3AIUpdateInterface::fromAI(ai)->ra3LeftFactory();
		}
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		SageState::prepareChild( child );
		child->setCursor( pathStart( getMachineOwner(), getMachineOwner()->getAI() ) );
		child->setFlags( exitProduction() ? SageChildMachine::CHILD_EXIT_PRODUCTION : 0 );
	}
	/** Xfer Method
		* Version Info
		* 1: SageState's alone (its version 1, the child), as written before P-D PF-15; still written (and so in the CRC,
		*    AIUpdateInterface::crc being its xfer) while CSE_RA3_EXITLOCO_OLD=1 or not rules 4, as before
		* 2: (P-D PF-15 M-21) this version, SageState's, then the locomotor set kept (802610's state +36)
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		if ( xfer->getXferMode() != XFER_LOAD && !exitLocoNew() )
		{
			SageState::xfer( xfer );
			return;
		}
		XferVersion currentVersion = 2;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		if ( version >= 2 )
		{
			SageState::xfer( xfer );
			xfer->xferInt( &m_keptSet );
			return;
		}
		// a version-1 save: the byte read was SageState's own version (1); the rest of its xfer (whether there is a
		// child, then the child) as SageState::xfer reads it, and no set kept
		Bool hasChild = m_child != nullptr;
		xfer->xferBool( &hasChild );
		if ( xfer->getXferMode() == XFER_LOAD )
		{
			if ( hasChild && childDef() == nullptr )
				throw XFER_INVALID_PARAMETERS;	// (a child its row has not: as SageState::xfer's SC_INVALID_DATA)
			if ( hasChild && m_child == nullptr )
				m_child = newInstance(SageChildMachine)( getMachineOwner(), childDef() );
			else if ( !hasChild && m_child != nullptr )
			{
				m_child->halt();
				deleteInstance( m_child );
				m_child = nullptr;
			}
		}
		if ( hasChild )
			xfer->xferSnapshot( m_child );
		m_keptSet = (Int)LOCOMOTORSET_INVALID;
	}
private:
	Bool exitProduction() const { return getDef().id == ra3Of( AI_FOLLOW_EXITPRODUCTION_PATH ); }
	Int m_keptSet;		///< (P-D PF-15) 802610's state +36: the locomotor set it had (-1: none kept)
};
RA3UnitFollowPathState::~RA3UnitFollowPathState() { }

/// 2 UnitAIFollowWaypointPathAsTeamState, 3 UnitAIFollowWaypointPathState (mode 7; enter 7F5F10 / 7F5E30;
/// update 7F49B0; cleanup not in the exports) with 802830 (its a4 = 0 rows), and 4 / 5
/// UnitAIFollowWaypointPathExactState (enter 7F5F50, round 18 mover.c, E1: 3's enter (7F5E30), then with a child the
/// child's virtual +76(1), no locomotor: failure, AI+1084 1, Loc64 |= 2) with 802830's Exact rows (a4 != 0). 7F5E30: the machine's waypoint (+128)
/// the root's (7F5D90: wayStart), none: failure; the offset (+136 / +140) the state's vt+84: 3's none (7F5D70), 2's, 4's and 5's its place in the
/// team, Object+1116 / +1120, and the group's speed (820360); then a team's machine (7F5F10: wayTeamNew). Exact: AI+1084 is
/// setCanPathThroughUnits, Loc64 2 setAllowInvalidPosition. Cleanup (7F5EC0; 7F5FC0): AI392 0, the child gone; Exact: AI+1084 off, invalid
/// positions no longer allowed; the path goes with 86 (802FD0; ours here)
class RA3UnitFollowWaypointPathState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitFollowWaypointPathState, "RA3UnitFollowWaypointPathState" )
public:
	RA3UnitFollowWaypointPathState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ),
		m_wayID( -1 ) { m_offset.x = m_offset.y = 0.0f; }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( ai == nullptr )
			return STATE_FAILURE;
		const Waypoint *way = static_cast<AIStateMachine *>( getMachine() )->getGoalWaypoint();
		m_offset.x = m_offset.y = 0.0f;
		if ( wayTeamNew() )
		{
			way = wayStart( obj, way );
			if ( asTeam() )
				obj->getFormationOffset( &m_offset );		// (820360)
		}
		else if ( asTeam() )
		{
			// (820360, E1) its own place in the team, Object +1116 / +1120, that the order left (805640: setTeamPlaces)
			if ( RA3GroupOrders::withoutGroups() )
				obj->getFormationOffset( &m_offset );
			else if ( AIGroup *group = ai->getGroup() )
			{
				Coord3D center;
				group->getCenter( &center );
				m_offset.x = obj->getPosition()->x - center.x;
				m_offset.y = obj->getPosition()->y - center.y;
			}
			if ( obj->getTeam() )
			{
				if ( way )
					obj->getTeam()->setCurrentWaypoint( way );
				else
					way = obj->getTeam()->getCurrentWaypoint();
			}
		}
		if ( way == nullptr )
			return STATE_FAILURE;
		m_wayID = (Int)way->getID();
		if ( exact() )
		{
			RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor();
			if ( loco == nullptr )
				return STATE_FAILURE;
			ai->setCanPathThroughUnits( TRUE );
			loco->setAllowInvalidPosition( TRUE );
		}
		const StateReturnType result = enterChild();
		if ( SageChildMachine *child = getChild() )
			child->setFlags( child->getFlags() & ~CHILD_TEAM_LATER );		// (7F5F10)
		return result;
	}
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override
	{
		releaseChild();
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai == nullptr )
			return;
		ai->setPathExtraDistance( 0 );
		ai->destroyPath();
		if ( RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
		{
			if ( !wayTeamNew() )		// (7F5EC0, 7F5FC0, E1: neither)
			{
				loco->setUsePreciseZPos( false );
				loco->setUltraAccurate( false );
			}
			if ( exact() )
				loco->setAllowInvalidPosition( false );
		}
		if ( exact() )
			ai->setCanPathThroughUnits( FALSE );
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		SageState::prepareChild( child );
		child->setCursor( m_wayID );
		child->setOffset( m_offset );
		child->setFlags( ( asTeam() ? SageChildMachine::CHILD_AS_TEAM : 0 ) | ( exact() ? SageChildMachine::CHILD_EXACT : 0 ) |
			( asTeam() && wayTeamNew() ? CHILD_TEAM_LATER : 0 ) );
	}
private:
	Bool asTeam() const
	{
		return getDef().param == (Int)AI_FOLLOW_WAYPOINT_PATH_AS_TEAM || getDef().param == (Int)AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT ||
			( exact() && wayTeamNew() );
	}
	Bool exact() const
	{
		return getDef().param == (Int)AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT || getDef().param == (Int)AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT;
	}
	Int m_wayID;				///< (only for prepareChild)
	Coord2D m_offset;
};
RA3UnitFollowWaypointPathState::~RA3UnitFollowWaypointPathState() { }

State *makeStartPathMove( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3StartPathMoveState)( machine, def ); }
State *makeEndPathMove( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3EndPathMoveState)( machine, def ); }
State *makeStartWaypointPathMove( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3StartWaypointPathMoveState)( machine, def ); }
State *makeEndWaypointPathMove( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3EndWaypointPathMoveState)( machine, def ); }
State *makeCreatePathExact( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3CreatePathExactState)( machine, def ); }
State *makeFollowPath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitFollowPathState)( machine, def ); }
State *makeFollowWaypointPath( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitFollowWaypointPathState)( machine, def ); }

/// 8026D0's 86: 7FDA00 -> 83 (C57ADC)
const SageFsm::CondDef PATH_MOVE_CONDS[] = { { &noPath, 83, 0, "no path" } };
/// 7F5C90 (E2: no function of IDA's, only the table C57AFC names it): the machine goes as a team (its virtual +80, 7ED970: +148) and the team is on its way
/// to another waypoint (Team +48) than the machine (+128). The first of them at the end of a leg writes the next one there (84: 7F5740), and the others leave
/// theirs where they are and go for that too. CSE_RA3_TEAM_WAYPOINT_OLD=1: each goes to the end of its leg first
Bool teamIsFurther( State *state, Int arg )
{
	const SageChildMachine *machine = childOf( state );
	if ( !teamsWay( machine ) || !stateOf112( CSE_LOGIC_ENV("CSE_RA3_TEAM_WAYPOINT_OLD") ) )
		return false;
	Team *team = state->getMachineOwner()->getTeam();
	const Waypoint *way = team != nullptr ? team->getCurrentWaypoint() : nullptr;
	return way != nullptr && (Int)way->getID() != machine->getCursor();
}
/// 802830's 86, both kinds (C57AFC, E2)
const SageFsm::CondDef WAYPOINT_MOVE_CONDS[] =
{
	{ &noPath,        83, 0, "no path" },
	{ &teamIsFurther, 83, 0, "the team is on its way to another waypoint (7F5C90)" },
};

/// 8026D0 FollowPathStateMachine (state_defs_r18.tsv, the original's order: 83 the default). 85's param 1: the
/// destination adjusted only at the path's last point (see RA3CreatePathState)
const SageFsm::StateDef FOLLOW_PATH_ROWS[] =
{
	{ 83, "UnitAIStartPathMoveState", &makeStartPathMove,    0, 85, EXIT_MACHINE_WITH_SUCCESS, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAICreatePathState",    &makeCreatePath,       1, 86, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",    &makeMoveToGoalOnPath, 0, 84, EXIT_MACHINE_WITH_FAILURE, PATH_MOVE_CONDS, 1, nullptr, 0 },
	{ 84, "UnitAIEndPathMoveState",   &makeEndPathMove,      0, 83, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef FOLLOW_PATH_MACHINE =
{
	"FollowPathStateMachine", 0x8026D0, FOLLOW_PATH_ROWS, (UnsignedShort)( sizeof(FOLLOW_PATH_ROWS) / sizeof(FOLLOW_PATH_ROWS[0]) )
};

/// 802830 FollowWaypointPathStateMachine (state_defs_r18.tsv, its a4 = 0 rows, the original's order: 83 the default)
const SageFsm::StateDef FOLLOW_WAYPOINT_PATH_ROWS[] =
{
	{ 83, "UnitAIStartWaypointPathMoveState", &makeStartWaypointPathMove, 0, 85, EXIT_MACHINE_WITH_SUCCESS, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAICreatePathState",            &makeCreatePath,            1, 86, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",            &makeMoveToGoalOnPath,      0, 84, EXIT_MACHINE_WITH_FAILURE, WAYPOINT_MOVE_CONDS, 2, nullptr, 0 },
	{ 84, "UnitAIEndWaypointPathMoveState",   &makeEndWaypointPathMove,   0, EXIT_MACHINE_WITH_SUCCESS, 83, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef FOLLOW_WAYPOINT_PATH_MACHINE =
{
	"FollowWaypointPathStateMachine", 0x802830, FOLLOW_WAYPOINT_PATH_ROWS,
	(UnsignedShort)( sizeof(FOLLOW_WAYPOINT_PATH_ROWS) / sizeof(FOLLOW_WAYPOINT_PATH_ROWS[0]) )
};

/// 802830's Exact rows (a4 != 0, fsm_child.c 36-75: 83, 85 CreatePathExact, 86, then it returns: no 84; 86's condition
/// taken as the other rows' 7FDA00 -> 83). 86's success is 84, a number this machine has not: (F2 part 3, IDA round 19
/// 19.6.3.1, E1 609B20 fsm19.c 144-203, round 11 6015C0 / 6039A0) 86 leaves, the machine is left with no state, the
/// frame goes on (0), and its next update fails (-2): so the root's 4 / 5 (7F49B0 passes the child's result on) fail a
/// frame after 86's success (to 0, as their success would). Ours: SageChildMachine's empty state under 84
/// (SageEmptyState); CSE_RA3_UNDEFINED_STATE_OLD=1: the end with success at once, as F2 part 2 took it
const SageFsm::StateDef FOLLOW_WAYPOINT_PATH_EXACT_ROWS[] =
{
	{ 83, "UnitAIStartWaypointPathMoveState", &makeStartWaypointPathMove, 0, 85, EXIT_MACHINE_WITH_SUCCESS, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAICreatePathExactState",       &makeCreatePathExact,       0, 86, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",            &makeMoveToGoalOnPath,      0, 84, EXIT_MACHINE_WITH_FAILURE, WAYPOINT_MOVE_CONDS, 2, nullptr, 0 },
};
const SageFsm::MachineDef FOLLOW_WAYPOINT_PATH_EXACT_MACHINE =
{
	"FollowWaypointPathStateMachine (Exact)", 0x802830, FOLLOW_WAYPOINT_PATH_EXACT_ROWS,
	(UnsignedShort)( sizeof(FOLLOW_WAYPOINT_PATH_EXACT_ROWS) / sizeof(FOLLOW_WAYPOINT_PATH_EXACT_ROWS[0]) )
};

//-------------------------------------------------------------------------------------------------
// (rules 4, F4) the attack-moves: mode 7's roots 33 UnitAIAttackMoveToGoalState (child 813280
// AttackMoveToGoalStateMachine), 34 / 35 UnitAIAttackMoveFollowWaypointPathState (813190
// AttackMoveFollowWaypointPathStateMachine) and 59 UnitAIAttackMoveFollowPathAsTeamState (813070
// AttackMoveFollowPathAsTeamStateMachine). IDA round 20 C 20.5.3 (claude_docs/r20_results_C.md; the pseudo-code
// ida_exports_round20/.../20261105T041536Z_b1234/fsurvey.c and atk20.c, the rows state_defs_r20.tsv, root_callbacks.tsv,
// factories.tsv, E1). The unit moves (813280's 1 with 803CB0; 813190 / 813070: the path machines' 83 -> 85 -> 86 -> 84)
// and while it moves 80DCB0 ("my targeting has a victim I can attack now") takes it to 10, a UnitAIAttackObjectState
// whose +36 is 0: its child 81FCC0 gets the goal type 0 and follows the owner's current victim. 10's success and failure
// go back to the move: 1 (the move to the root's point again), or 83 (the path again from where it is).
// Before RA3TargetRecord: (1) the victim: the original's AI target record (AI+1156; its own upkeep 837E90 only writes the record,
// IDA round 23 B 23.4.3, E1; Alt_or892 reads it, else the weapon set's first other target) finds it; ours Generals'
// look round (lookRound: getNextMoodTarget) when 80DCB0 is asked; (2) status 153 by its index (8019C0 /
// 801A40, E1): its name in our list is SPECIALABILITY_ACTIVE (the list's; 2026-11-08: the list is the SDK's
// ObjectStatus.xsd order for 0..206, 153 included; IDA round 21 A item 6: no reader
// on the firing path); (3) 59: nothing in our engine asks for it (no Generals AIStateType; the original's sender not
// known): its row is there, unreached. Round 23 B 23.4.4 (E1): 80DCB0's Gate_or3 == 3 is "7AE610 != NOT_POSSIBLE" (no
// range test; CSE_RA3_ATTACKMOVE_INRANGE_OLD=1: in range only, as prepared before), 80DAD0 also has 7FDA30 (the
// enclosures: ours ENCLOSED by index only) and the owner's status 78 (CSE_RA3_ATTACKMOVE_VALID_OLD=1: without). The
// miners' modes 9 / 10 keep their 33 / 34 / 35 neutral (MINER_ROOT). CSE_RA3_ATTACKMOVE_OLD=1: 33 / 34 / 35 neutral
// (Generals' AIAttackMoveToState / AIAttackFollowWaypointPathState) and no 59, as before
//-------------------------------------------------------------------------------------------------

/// (F4) CSE_RA3_ATTACKMOVE_OLD=1: 33 / 34 / 35 neutral and no 59 (buildAttackMoveRows), as before
Bool attackMoveOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACKMOVE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACKMOVE_OLD")[0] == '1';
	return old;
}

/// (F4 old way 2) CSE_RA3_ATTACKMOVE_STATUS_OFF=1: 33 leaves status 153 alone (to tell its share of a CRC change)
Bool attackMoveStatusOff()
{
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_ATTACKMOVE_STATUS_OFF") && CSE_LOGIC_ENV("CSE_RA3_ATTACKMOVE_STATUS_OFF")[0] == '1';
	return off;
}

/// an object status by the original's index (Slot_code362's argument): set only when our list (RA3AILayout.inl, the
/// SDK's names) gives that index the name
void setStatusAt( Object *obj, Int index, const char *name, Bool on )
{
	if ( ra3Status( name ) == index )
		RA3WeaponStatuses::set( obj, name, on );
}

/// (rules 4, S-C3) CSE_RA3_SYMPATHY_OLD=1: no Sympathy (835930) in the look
Bool sympathyOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_SYMPATHY_OLD") && CSE_LOGIC_ENV("CSE_RA3_SYMPATHY_OLD")[0] == '1';
	return old;
}

/// (S-C3) can the owner attack it (before RA3TargetRecord; for Gate_accept132's and 826310's attack test: POSSIBLE or POSSIBLE_AFTER_MOVING)
Bool lookAccepts( Object *obj, Object *target )
{
	if ( target == nullptr || target->isEffectivelyDead() )
		return false;
	const CanAttackResult r = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, target, CMD_FROM_AI );
	if ( r == ATTACKRESULT_POSSIBLE_AFTER_MOVING && RA3WeaponSet::ra3CarriedReachOn() )	// (7454F0: what it is in would have to move)
	{
		const Object *outer = obj->getContainedBy();
		while ( outer != nullptr && outer->getContainedBy() != nullptr )
			outer = outer->getContainedBy();
		if ( outer != nullptr && outer->isKindOf( KINDOF_IMMOBILE ) )
			return false;
	}
	return r == ATTACKRESULT_POSSIBLE || r == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
}

/// (S-C3) the look's radius (getNextMoodTarget's: the second scan's, else the vision as the mood adjusts it)
Real lookRadius( Object *obj, Real scanRadius )
{
	return scanRadius > 0.0f ? scanRadius
		: RA3TargetScan::vision( obj, AI_VISIONFACTOR_OWNERTYPE | AI_VISIONFACTOR_MOOD );
}

Real secondScanMultiple( const Object *obj );	// (S-D, below)

/// (rules 4, S-C3; IDA round 35 R35-13, symp35 826310 (0,1,1,1) / 80E6A0 / 7F2B00, E1; r32 los32 719040 / 6FCA80, E1)
/// 826310's range gate on a friend's target: with 7FE5D0 true (CheckVisionRange, or the stances 0 / 1) 80E6A0 asks
/// 7F2B00: within the owner's vision (6FCA80) x the record's +32 (S-D's multiple) x 1 (x 2 with the owner's weapon's
/// +304 flag) beyond both bounding circles (719040: the 2D centre distance, the view sector when the view angle is
/// below 360); without 7FE5D0 the C50428 filter (851C20: not known, accepted). All of it before RA3TargetRecord only: x 1 always, the sector left
/// out (Red Alert 3's units see all round), 7FE5D0 taken as true, 7F2B70's cache (the attack test kept 12 frames per
/// target) left out
Bool sympathyInVision( Object *obj, Object *t )
{
	const Real r = obj->getVisionRange() * secondScanMultiple( obj ) + obj->getGeometryInfo().getBoundingCircleRadius()
		+ t->getGeometryInfo().getBoundingCircleRadius();
	return ThePartitionManager->getDistanceSquared( obj, t, FROM_CENTER_2D ) <= r * r;
}

/// (rules 4, S-C3; IDA round 27 sm27 835930 / 8378F0, E1, read offline 11-20; R34-07: SympathyRange; round 35 R35-13,
/// symp35, E1) a scan's friends: with SympathyRange (the record's data +12) above 0 and the stance AGGRESSIVE (the
/// stance module's 1), the owner's friends within SympathyRange of it (835930: the partition query 9977E0 from its
/// position (+0x38), its arguments 0 and 1: the 2D centre distance, nearest first as Generals' enums, E0). Its three
/// filters (R35-13, E1): BEF5F0 (6DE990: the relationship of the owner's player to the other's team is 2, allies: the
/// own player's too), BE8FEC (6DEB20: not the owner), BE8FCC (6DE800: not dead, +0x471 bit 0); no "has an AI" filter
/// (8378F0 reads each friend's target through Alt_or892: none, nothing). The scan found nothing: the first friend's
/// target that is alive, not one the friend took from a friend itself (its +156), and that 826310 (0,1,1,1) accepts
/// (Gate_accept132, then the attack test (7AF7B0: POSSIBLE, or after moving when the owner can move) and the range gate
/// sympathyInVision; lookAccepts + sympathyInVision) -> taken, the owner's +156 on. It found one: the first friend's
/// target within the look's radius that it can attack (a candidate of its own) first. Before RA3TargetRecord.
/// CSE_RA3_SYMPATHY_OLD=1, not rules 4, no chooser data: as found
Object *sympathyPick( Object *obj, AIUpdateInterface *ai, Object *found, Real scanRadius )
{
	if ( sympathyOld() || !RA3Pathfinder::ra3Rules4Game() || !RA3AIUpdateInterface::fromAI(ai)->ra3ChooserData() )
		return found;
	const Real range = RA3AIUpdateInterface::fromAI(ai)->getRA3SympathyRange();
	if ( range <= 0.0f || !RA3AIUpdateInterface::fromAI(ai)->ra3StancesApply() || RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() != RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE )
		return found;
	PartitionFilterPlayerAffiliation affiliation( obj->getControllingPlayer(), PartitionFilterRelationship::ALLOW_ALLIES, true );
	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &affiliation, &alive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( obj->getPosition(), range, FROM_CENTER_2D,
		filters, ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder hold( iter );
	const Real radius = lookRadius( obj, scanRadius );
	for ( Object *friendObj = iter->first(); friendObj != nullptr; friendObj = iter->next() )
	{
		AIUpdateInterface *friendAI = friendObj != obj ? friendObj->getAI() : nullptr;
		Object *t = friendAI != nullptr ? friendAI->getCurrentVictim() : nullptr;
		if ( t == nullptr || t->isEffectivelyDead() )
			continue;
		if ( found == nullptr )
		{
			if ( RA3AIUpdateInterface::fromAI(friendAI)->ra3SympathyTarget() || !lookAccepts( obj, t ) || !sympathyInVision( obj, t ) )
				continue;
			RA3AIUpdateInterface::fromAI(ai)->setRA3SympathyTarget( TRUE );
			return t;
		}
		if ( ThePartitionManager->getDistanceSquared( obj, t, FROM_CENTER_2D ) <= radius * radius && lookAccepts( obj, t ) )
			return t;
	}
	return found;
}

/// (rules 4, S-C3; gs27 837E90 / tu27 8264F0, sm27 8378F0, E1) with a live target, ReacquireDelay since the last scan:
/// the scan again (8378F0 clears +36 first): the target kept while it is still one of the scan's candidates (before RA3TargetRecord:
/// within the look's radius and attackable), else what the scan finds (the friends' too: sympathyPick), else none (the
/// AI's victim cleared)
Object *rescanKept( Object *obj, AIUpdateInterface *ai, Object *victim, Bool idle, Real scanRadius )
{
	const Real radius = lookRadius( obj, scanRadius );
	if ( ThePartitionManager->getDistanceSquared( obj, victim, FROM_CENTER_2D ) <= radius * radius && lookAccepts( obj, victim ) )
	{
		RA3AIUpdateInterface::fromAI(ai)->ra3NoteScan();
		return victim;
	}
	RA3AIUpdateInterface::fromAI(ai)->ra3ScanDueNow();
	Object *found = sympathyPick( obj, ai, ai->getNextMoodTarget( true, idle, scanRadius ), scanRadius );
	ai->setCurrentVictim( found );
	return found;
}

/// (F4; F5) with RA3TargetRecord on the record's target and nothing else (6FC780); the rest is the old switch's: the original's targeting module (AI+1156, what Alt_or892 reads first) finds the owner's victim
/// outside the machines (not exported). Ours: a live victim is kept; with none, Generals' look round (getNextMoodTarget
/// with its own timing, the mood and the stance; idle: also AutoAcquireEnemiesWhenIdle), and what it finds becomes the
/// AI's current victim (the machines' goal type 0 reads it: SageChildMachine::goalObject). (D4-1 (b)) scanRadius > 0: the
/// look round's radius that and no weapon range cut (guardVictim's second scan)
Object *lookRound( Object *obj, Bool idle, Real scanRadius = 0.0f )
{
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr )
		return nullptr;
	Object *victim = ai->getCurrentVictim();
	if ( RA3TargetRecord::on() )
		return victim;	// (6FC780: the states only read it, 837E90 looks)
	if ( victim != nullptr && !victim->isEffectivelyDead() )
	{
		// (S-C3) with a live target the reacquire scan when it is due (8264F0's +4: rescanKept)
		if ( RA3AIUpdateInterface::fromAI(ai)->ra3ScanTimerOn() && RA3AIUpdateInterface::fromAI(ai)->ra3ReacquireDue() )
			return rescanKept( obj, ai, victim, idle, scanRadius );
		return victim;
	}
	// (S-C3) a look that scanned (its timer moved: 8378F0) takes the friends' targets into account (sympathyPick)
	const UnsignedInt dueBefore = ai->getNextMoodCheckTime();
	Object *found = ai->getNextMoodTarget( true, idle, scanRadius );
	if ( ai->getNextMoodCheckTime() != dueBefore )
		found = sympathyPick( obj, ai, found, scanRadius );
	if ( found != nullptr )
	{
		ai->setCurrentVictim( found );
		return found;
	}
	return victim;
}

/// (F4, IDA round 23 B 23.4.4) CSE_RA3_ATTACKMOVE_INRANGE_OLD=1: 80DCB0 takes only our ATTACKRESULT_POSSIBLE (in range:
/// WeaponSet::getAbleToAttackSpecificObject gives POSSIBLE_AFTER_MOVING out of range), F4 as prepared before round 23
/// (whose test switch CSE_RA3_ATTACKMOVE_AFTERMOVING=1 is now the default and gone)
Bool attackMoveInRangeOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACKMOVE_INRANGE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACKMOVE_INRANGE_OLD")[0] == '1';
	return old;
}

/// (F4, IDA round 23 B 23.4.4) CSE_RA3_ATTACKMOVE_VALID_OLD=1: 80DAD0 without 7FDA30 and the owner's status 78 (F4 as
/// prepared before round 23: dead and destroyed only)
Bool attackMoveValidOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ATTACKMOVE_VALID_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACKMOVE_VALID_OLD")[0] == '1';
	return old;
}

/// 7FDA30 (IDA round 23 B 23.4.4, f3e23.c E1; 80DB20 asks it too): the victim out of the owner's reach by the
/// enclosures: its +1004 id resolves (744E70) and the owner's (+180's first object, its +48) is not the victim's +220 ->
/// true; the victim's status 64 (+136 bit 0: ENCLOSED in our list, EncloseBehavior's, 23.4.1) -> true; else
/// their two domes' zones differ (7D1670's): victimShutAway. CSE_RA3_VICTIM_ZONE_OLD=1: ENCLOSED alone
Bool victimEnclosed( const Object *obj, const Object *victim )
{
	if ( victimZonesOn() )
		return victimShutAway( obj, victim );
	static const Int enclosed = ra3Status( "ENCLOSED" );
	return enclosed == 64 && RA3WeaponStatuses::isOn( victim, enclosed );
}

/// 80DCB0 (IDA round 20 C 20.5.3; round 23 B 23.4.4, f3e23.c E1): the owner's victim (Alt_or892: the AI target record's,
/// AI+1156, else the weapon set's first other target; ours lookRound), a weapon (Any_or892), the victim valid
/// (80DAD0: not dead (+1137 bit 0), not destroyed (status 0), not 7FDA30 (victimEnclosed), the owner's status 78 (+136
/// 0x4000; RUNNING_DOWN_FROM_BEHIND in our list, by index) off) and Gate_or3 == 3 with the AI's command source (vt+648).
/// Gate_or3's 3 is its command wrapper's vt+28 (7C30D0: 7AE610(owner, 0, victim, source) != 0, capstone E2): 7AE610's
/// result is Generals' AttackResult, so any but NOT_POSSIBLE (POSSIBLE, POSSIBLE_AFTER_MOVING, INVALID_SHOT): no range
/// test. CSE_RA3_ATTACKMOVE_INRANGE_OLD=1: ATTACKRESULT_POSSIBLE only; CSE_RA3_ATTACKMOVE_VALID_OLD=1: 80DAD0 without
/// 7FDA30 and status 78
Bool attackMoveVictim( State *state, Int arg )
{
	Object *obj = state->getMachineOwner();
	const AIUpdateInterface *ai = obj->getAI();
	const Object *victim = lookRound( obj, FALSE );
	if ( ai == nullptr || victim == nullptr || victim->isEffectivelyDead() || victim->isDestroyed() || !obj->hasAnyWeapon() )
		return false;
	if ( !attackMoveValidOld() )
	{
		static const Int runningDown = ra3Status( "RUNNING_DOWN_FROM_BEHIND" );
		if ( victimEnclosed( obj, victim ) || ( runningDown == 78 && RA3WeaponStatuses::isOn( obj, runningDown ) ) )
			return false;
	}
	const CanAttackResult can = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, victim, ai->getLastCommandSource() );
	if ( attackMoveInRangeOld() )
		return can == ATTACKRESULT_POSSIBLE;
	return can != ATTACKRESULT_NOT_POSSIBLE;
}

/// 33 UnitAIAttackMoveToGoalState (C54850; enter 8019C0, update 7F49B0, cleanup 801A40, fsurvey.c E1): the child from
/// its factory (813370 -> 813280, goal type 0), the root's point (+44) with the root's angle (+84: ours the AI's order
/// facing, as root 1's 609A70), status 153 on (when it is off), the child's default state. Cleanup: 153 off, the child
/// goes
/// CustomSageEngine (rules 4, result-A package 1; R40A-1 / R41A-4, E2: 801A0B writes the object's model-condition word 4 (+0xB0) bit
/// 25, the model condition 153 ATTACK_MOVING, then 6FB4E0(153, 1); 801A58 clears it; status 153 SPECIALABILITY_ACTIVE is the
/// abilities' only: 73F6E0 / 773E10) the model condition ATTACK_MOVING, not status 153 (the Shogun battleship keeps its guns
/// attack-moving: its ram weapons want status 153). CSE_RA3_ATTACKMOVE_MC153_OLD=1:
/// status 153, as before
class RA3UnitAttackMoveToGoalState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitAttackMoveToGoalState, "RA3UnitAttackMoveToGoalState" )
public:
	RA3UnitAttackMoveToGoalState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( RA3AIUpdateInterface::ra3AttackMoveMc153On() )
			getMachineOwner()->setModelConditionState( MODELCONDITION_ATTACK_MOVING );
		else if ( !attackMoveStatusOff() )
			setStatusAt( getMachineOwner(), 153, "SPECIALABILITY_ACTIVE", TRUE );
		return enterChild();
	}
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override
	{
		if ( RA3AIUpdateInterface::ra3AttackMoveMc153On() )
			getMachineOwner()->clearModelConditionState( MODELCONDITION_ATTACK_MOVING );
		else if ( !attackMoveStatusOff() )
			setStatusAt( getMachineOwner(), 153, "SPECIALABILITY_ACTIVE", FALSE );
		releaseChild();
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		child->setGoalType( 0 );
		Real facing = FLT_MAX;
		const AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( rotateAngleOld() || ai == nullptr || !RA3AIUpdateInterface::fromAI(ai)->getRA3FinalFacing( &facing ) )
			facing = FLT_MAX;
		child->setGoalPoint( getMachineGoalPosition(), facing );
	}
};
RA3UnitAttackMoveToGoalState::~RA3UnitAttackMoveToGoalState() { }

State *makeAttackMoveToGoal( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitAttackMoveToGoalState)( machine, def ); }

/// 813280's 1 (C59E98): 80DCB0 -> 10
const SageFsm::CondDef ATTACK_MOVE_GOAL_CONDS[] = { { &attackMoveVictim, 10, 0, "victim to attack (80DCB0)" } };
/// 813190's 86 (C59DE4): 7FDA00 -> 83, 80DCB0 -> 10
const SageFsm::CondDef ATTACK_MOVE_WAYPOINT_CONDS[] =
{
	{ &noPath,           83, 0, "no path" },
	{ &attackMoveVictim, 10, 0, "victim to attack (80DCB0)" },
};
/// 813070's 86 (C59D34): 7FDA00 -> 86 (itself: the original's row), 80DCB0 -> 10
const SageFsm::CondDef ATTACK_MOVE_PATH_CONDS[] =
{
	{ &noPath,           86, 0, "no path" },
	{ &attackMoveVictim, 10, 0, "victim to attack (80DCB0)" },
};

/// 813280 AttackMoveToGoalStateMachine (state_defs_r20.tsv, E1; StateMachine_ctor's goal type 0: 1 the default)
const SageFsm::StateDef ATTACK_MOVE_TO_GOAL_ROWS[] =
{
	{ 1,  "UnitAIMoveToGoalState",   &makeMoveToGoal,   0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE,
		ATTACK_MOVE_GOAL_CONDS, 1, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 10, "UnitAIAttackObjectState", &makeAttackVictim, (Int)AI_ATTACK_OBJECT, 1, 1, nullptr, 0, &ATTACK_OBJECT_MACHINE,
		SageFsm::SF_ATTACK },
};
const SageFsm::MachineDef ATTACK_MOVE_TO_GOAL_MACHINE =
{
	"AttackMoveToGoalStateMachine", 0x813280, ATTACK_MOVE_TO_GOAL_ROWS,
	(UnsignedShort)( sizeof(ATTACK_MOVE_TO_GOAL_ROWS) / sizeof(ATTACK_MOVE_TO_GOAL_ROWS[0]) )
};

/// 813190 AttackMoveFollowWaypointPathStateMachine (fsurvey.c 813190, E1: 802830's rows with a3 = a4 = 0, then 86 again
/// with its conditions and 10 -> 83 / 83; 83 the default)
const SageFsm::StateDef ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_ROWS[] =
{
	{ 83, "UnitAIStartWaypointPathMoveState", &makeStartWaypointPathMove, 0, 85, EXIT_MACHINE_WITH_SUCCESS, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAICreatePathState",            &makeCreatePath,            1, 86, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",            &makeMoveToGoalOnPath,      0, 84, EXIT_MACHINE_WITH_FAILURE,
		ATTACK_MOVE_WAYPOINT_CONDS, 2, nullptr, 0 },
	{ 84, "UnitAIEndWaypointPathMoveState",   &makeEndWaypointPathMove,   0, EXIT_MACHINE_WITH_SUCCESS, 83, nullptr, 0, nullptr, 0 },
	{ 10, "UnitAIAttackObjectState",          &makeAttackVictim,          (Int)AI_ATTACK_OBJECT, 83, 83, nullptr, 0,
		&ATTACK_OBJECT_MACHINE, SageFsm::SF_ATTACK },
};
const SageFsm::MachineDef ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_MACHINE =
{
	"AttackMoveFollowWaypointPathStateMachine", 0x813190, ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_ROWS,
	(UnsignedShort)( sizeof(ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_ROWS) / sizeof(ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_ROWS[0]) )
};

/// 813070 AttackMoveFollowPathAsTeamStateMachine (fsurvey.c 813070, E1: 8026D0's rows, then 86 again with its
/// conditions and 10 -> 83 / 83; 83 the default)
const SageFsm::StateDef ATTACK_MOVE_FOLLOW_PATH_ROWS[] =
{
	{ 83, "UnitAIStartPathMoveState", &makeStartPathMove,    0, 85, EXIT_MACHINE_WITH_SUCCESS, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAICreatePathState",    &makeCreatePath,       1, 86, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",    &makeMoveToGoalOnPath, 0, 84, EXIT_MACHINE_WITH_FAILURE, ATTACK_MOVE_PATH_CONDS, 2, nullptr, 0 },
	{ 84, "UnitAIEndPathMoveState",   &makeEndPathMove,      0, 83, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 10, "UnitAIAttackObjectState",  &makeAttackVictim,     (Int)AI_ATTACK_OBJECT, 83, 83, nullptr, 0, &ATTACK_OBJECT_MACHINE,
		SageFsm::SF_ATTACK },
};
const SageFsm::MachineDef ATTACK_MOVE_FOLLOW_PATH_MACHINE =
{
	"AttackMoveFollowPathAsTeamStateMachine", 0x813070, ATTACK_MOVE_FOLLOW_PATH_ROWS,
	(UnsignedShort)( sizeof(ATTACK_MOVE_FOLLOW_PATH_ROWS) / sizeof(ATTACK_MOVE_FOLLOW_PATH_ROWS[0]) )
};

/// (F4) mode 7's rows (810BD0, root_callbacks.tsv, success and failure 0): 33 (8019C0 / 801A40); 34 and 35 (one class
/// C57808, one factory 813250 -> 813190: 3's enter 7F5E30 and cleanup 7F5EC0, so RA3UnitFollowWaypointPathState; its
/// child's virtual +80 is its +148 byte, 0 (802830's a3), and the state's +84 7F5D70 gives the offset (0, 0): neither is
/// as a team, 35 neither); 59 (6's enter 7F5BF0 and cleanup 7F5C30: RA3UnitFollowPathState; param -1: no AIStateType).
/// Put into UNIT_ROOT by buildAttackMoveRows
const SageFsm::StateDef ATTACK_MOVE_ROWS[] =
{
	{ ra3Of( AI_ATTACK_MOVE_TO ), "UnitAIAttackMoveToGoalState", &makeAttackMoveToGoal, (Int)AI_ATTACK_MOVE_TO,
		ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, &ATTACK_MOVE_TO_GOAL_MACHINE, 0 },
	{ ra3Of( AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS ), "UnitAIAttackMoveFollowWaypointPathState", &makeFollowWaypointPath,
		(Int)AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0,
		&ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_MACHINE, 0 },
	{ ra3Of( AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM ), "UnitAIAttackMoveFollowWaypointPathState", &makeFollowWaypointPath,
		(Int)AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0,
		&ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_MACHINE, 0 },
	{ RA3States::ATTACKMOVE_FOLLOW_PATH_AS_TEAM, "UnitAIAttackMoveFollowPathAsTeamState", &makeFollowPath, -1,
		ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, &ATTACK_MOVE_FOLLOW_PATH_MACHINE, 0 },
};

//-------------------------------------------------------------------------------------------------
// (rules 4, F5) the guard: mode 7's root 16 UnitAIGuardPositionState (child 8370C0 GuardPositionStateMachine) and 79
// UnitAIGuardAreaState (802BC0 GuardAreaStateMachine). IDA round 20 C (claude_docs/r20_results_C.md; fsurvey.c,
// state_defs_r20.tsv, root_callbacks.tsv, E1). An idle unit on the GUARD stance goes to 16 at once (0's 7F23C0(0) -> 16:
// IDLE_CONDS, now that 16 is native); 16 keeps its place: 1 moves to it (803CB0), 0 waits; 7FDBF0 (a victim and a
// weapon; on HOLD_POSITION / HOLD_FIRE also attackable now) takes 1 or 0 to 10 (the nested UnitAIAttackObjectState, goal
// type 0: F4's); 10 ends back at 1 (to the guard point again), or earlier: 7FDB60 (further from the point than the
// owner's 6FCA80 range) -> 1, 836700 (the path to the victim leaves that range) -> 8, a timed idle, -> 1.
// 7FDBF0 and the others read the target record (lookRound); 6FCA80 is guardRange. 1 UnitAIMoveToGuardGoalState (7FF410) is 1's class
// with its backUpToGuard; 0 UnitAIGuardIdleState (8805C0 / 8805C0: nothing) is 42's class without SF_BUSY; 79's 7F2370 is
// guardVictimOutside. 16's child may not pick (+124: CHILD_NO_PICK); AI vt+552(point) and 7053A0(owner, 1, 0): ra3GuardFrom; Id_Leaf and
// +140 bit 6: guardNotLeashed; 836700's weapon test: ChaseWeapon. Not here: 80 / 60 are mode 0's (816990 AIGuardObjectState / AIGuardRetaliateState), not in
// mode 7's machine: mode 7's 60 stays our neutral row (R5.7's guard-retaliate, which no GUARD-stance idle unit reaches
// now); 837850 (DisguiseGuardPosition) is mode 12's (F8). CSE_RA3_GUARD_OLD=1: 16 neutral (Generals' AIGuardState; the
// GUARD stance's idle then looks round as before, R5.7) and no 79, as before
//-------------------------------------------------------------------------------------------------

/// (F5) CSE_RA3_GUARD_OLD=1: 16 neutral and no 79 (buildGuardRows), as before
Bool guardOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GUARD_OLD") && CSE_LOGIC_ENV("CSE_RA3_GUARD_OLD")[0] == '1';
	return old;
}

/// (F5) 8370C0's 8's count: the constructor's (int64)(GameLogic+0x1BC x CDBC58) = 15 (IDA round 22 C item 1, E1: the
/// time scale 1.0 x 15.0)
const Int GUARD_WAIT_FRAMES = 15;

/// 6FCA80 (E1): the vision (+600), by modifier 17 VISION, which SageAttributeModifierPool puts into ours, and by a height bonus, 0 in all of the data's
/// objects (RA3VisionInfo). By +604 too, the map's objectVisionRangeMod: RA3ObjectExtension::applyMapProperties
Real guardRange( const Object *obj ) { return obj->getVisionRange(); }

/// (round 24 B 24.3) CSE_RA3_GUARD_LEASH_WEAPON_OLD=1: 16's leash as F5 left it (no Id_Leaf, ATTACHED or weapon test)
Bool guardLeashOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GUARD_LEASH_WEAPON_OLD") && CSE_LOGIC_ENV("CSE_RA3_GUARD_LEASH_WEAPON_OLD")[0] == '1';
	return old;
}

/// (round 24 B 24.3.1 / 24.3.2, E1) 6FB800 Id_Leaf: the stance AGGRESSIVE (the stance object's +56 == 1) and status 196
/// REPAIR_ALLIES_WHEN_IDLE; or status 102 ATTACHED (+140 bit 6): not leashed
Bool guardNotLeashed( const Object *obj )
{
	const AIUpdateInterface *ai = obj->getAI();
	if ( ai != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3StancesApply() && RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE
		&& RA3WeaponStatuses::isOn( obj, "REPAIR_ALLIES_WHEN_IDLE" ) )
		return true;
	return RA3WeaponStatuses::isOn( obj, "ATTACHED" );
}

/// (r27 D D4-1 (a)) CSE_RA3_GUARDVICTIM_RANGE_OLD=1: 7FDBF0's 3 only ATTACKRESULT_POSSIBLE (in range), as before
Bool guardVictimRangeOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GUARDVICTIM_RANGE_OLD") && CSE_LOGIC_ENV("CSE_RA3_GUARDVICTIM_RANGE_OLD")[0] == '1';
	return old;
}

/// (r27 D D4-1 (b)) CSE_RA3_HOLD_LOOK_VISION_OLD=1: a HOLD_POSITION unit's victim by Generals' look round within its
/// weapons' range (lookRound, F4 old way 1), as before
Bool holdLookVisionOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_HOLD_LOOK_VISION_OLD") && CSE_LOGIC_ENV("CSE_RA3_HOLD_LOOK_VISION_OLD")[0] == '1';
	return old;
}

/// (S-D, SM-10 (a); IDA round 34 R34-07, E1: 80E310 keeps the target record's +32 = max(1.0, each ObjectVisionRange's
/// Range; r33 C: 836A80's second scan reaches 6FCA80, the vision, times it) the second scan's multiple: the template's
/// (ThingTemplate::getRA3VisionScanMultiplier, the importer's; 1.0 unless written). Before RA3TargetRecord (its collect() has them) not ours: the scan's centre
/// (the guard point in the original's guard state 16, 7FE810: ours the owner's place) and its extra filter (836A80's
/// 745450 against the radius: BEF670's view sector, its template +288 not mapped: a full circle; C50428 / 851C20 not
/// known: true). Rules 4; CSE_RA3_VISION_MULT_OLD=1: 1.0, as before
Real secondScanMultiple( const Object *obj )
{
	if ( !RA3Pathfinder::ra3Rules4Game() )
		return 1.0f;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_VISION_MULT_OLD");
	if ( old != nullptr && old[0] == '1' )
		return 1.0f;
	return RA3VisionInfo::of(obj->getTemplate()).getScanMultiplier();
}

/// 7FDBF0 (fsurvey.c, E1; 8370C0's / 802BC0's 1 and 0 -> 10): the owner's victim (Alt_or892: ours lookRound, idle) and
/// a weapon (Any_or892); then true with no stance (6DE200 none) or a stance below 2 (GUARD, AGGRESSIVE: A81360 its index,
/// in RA3Stance's order), else Gate_or3 (through 6E6AA0) == 3. Ours also not a dead victim (our victim's pointer stays
/// until 10's cleanup). (r27 D 27.4.3 / D4-1, E1; the user 11-11: every HOLD_POSITION unit) (a) Gate_or3's 3 is 7C30D0's
/// "7AE610 != 0" (r23 B 23.4.4): any result but ATTACKRESULT_NOT_POSSIBLE, no range test (as attackMoveVictim);
/// CSE_RA3_GUARDVICTIM_RANGE_OLD=1: ATTACKRESULT_POSSIBLE only. (b) the victim of a unit on HOLD_POSITION: the target
/// record's second scan (8378F0 3625 for the stance ZId 2, 836A80 24051-24114, 80E700 20011-20017): a partition query
/// round the owner, its radius 6FCA80 (the vision: guardRange) x the record's
/// +32 (1.0 unless a selector says more: ours 1.0), each candidate within it (Point_or360) and no weapon range: ours the
/// look round's (the timing, the gates, the nearest live attackable enemy edge to edge) with that radius and without
/// WITHIN_ATTACK_RANGE (AIUpdateInterface::getNextMoodTarget's ra3ScanRadius). What it finds becomes the AI's victim (as
/// lookRound's), out of range too: HoldGround's 0 (820700, holdGroundVictim) still wants busy or in reach to leave, the
/// Mirage's DisguiseHoldGround 0 (GUARD_WAIT_CONDS) does not. With RA3TargetRecord on its collect() is 836A80, that filter in it; before it, not ours: the second scan's extra filter (836A80: 745450(owner)
/// <= the radius -> BEF670 with the radius, else C50428 with the record's +28) is not exported (r27 D 10-2): not ours;
/// the record's own scan timer (8264F0, the data's +0 / +4 seconds) is the look round's. Not here: the other look rounds
/// (attackMoveVictim, garrisonVictim). CSE_RA3_HOLD_LOOK_VISION_OLD=1: lookRound as for the other stances
Bool guardVictim( State *state, Int arg )
{
	Object *obj = state->getMachineOwner();
	const AIUpdateInterface *ai = obj->getAI();
	const Bool hold = ai != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3StancesApply() && RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION;
	// (round 24 B 24.3.2 / spec 4, E1: 7FDBF0 reads the target record, it does not look round itself) in 1, on the way
	// back to the guard point, only a victim already stored (no new look round: no turning back at the range's edge for
	// what is still in view); CSE_RA3_GUARD_LEASH_WEAPON_OLD=1: a look round in 1 too, as before
	const Object *victim = ( !guardLeashOld() && state->getID() == 1 ) ? ( ai != nullptr ? ai->getCurrentVictim() : nullptr )
		: lookRound( obj, TRUE, hold && !holdLookVisionOld() ? guardRange( obj ) * secondScanMultiple( obj ) : 0.0f );	// (S-D)
	if ( ai == nullptr || victim == nullptr || victim->isEffectivelyDead() || !obj->hasAnyWeapon() )
		return false;
	if ( !RA3AIUpdateInterface::fromAI(ai)->ra3StancesApply() || RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() < RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION )
		return true;
	const CanAttackResult can = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, victim, ai->getLastCommandSource() );
	if ( guardVictimRangeOld() )
		return can == ATTACKRESULT_POSSIBLE;
	return can != ATTACKRESULT_NOT_POSSIBLE;
}

/// the square of the 2D distance from a point to the machine's point (+44, the guard point)
Real fromGuardPoint2( State *state, const Coord3D *pos )
{
	const Coord3D *at = SageStateKernel::point( *state->getMachine() );
	const Real dx = pos->x - at->x, dy = pos->y - at->y;
	return dx * dx + dy * dy;
}

/// 7FDB60 (fsurvey.c, E1; 8370C0's 10 -> 1): the owner further (2D) from the machine's point than 6FCA80 (guardRange),
/// unless Id_Leaf or the owner's status 102 ATTACHED (+140 bit 6): guardNotLeashed
Bool guardTooFar( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	if ( !guardLeashOld() && guardNotLeashed( obj ) )	// (round 24 B 24.3.2: Id_Leaf, ATTACHED)
		return false;
	const Real range = guardRange( obj );
	// (diagnosis, reads only) CSE_RA3_GUARD_LOG=<object ID>: the test's numbers
	static const UnsignedInt s_guardLog = getenv( "CSE_RA3_GUARD_LOG" ) ? (UnsignedInt)atoi( getenv( "CSE_RA3_GUARD_LOG" ) ) : 0u;
	if ( s_guardLog != 0u && (UnsignedInt)obj->getID() == s_guardLog )
		fprintf( stderr, "[guard] f%u %u: 7FDB60 at %.0f %.0f, guard point %.0f %.0f, range %.0f, state %u\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getPosition()->x, obj->getPosition()->y, SageStateKernel::point( *state->getMachine() )->x,
			SageStateKernel::point( *state->getMachine() )->y, range, (unsigned)state->getID() );
	return fromGuardPoint2( state, obj->getPosition() ) > range * range;
}

/// 836700 (fsurvey.c, E1; 8370C0's 10 -> 8): not on the frame (object id + frame) % 15 == 0; not with Id_Leaf, the
/// owner's +140 bit 6 or 836700's weapon test (not known: left out); not while a path is asked for (AI+1072) or with
/// none (AI+336); then true when one of the path's points (ours its optimized points) is further from the machine's
/// point than 6FCA80, and then the targeting record is cleared (6DDC10 -> 835750: ours the AI's current victim none)
Bool guardPathLeaves( State *state, Int arg )
{
	Object *obj = state->getMachineOwner();
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr || ( (UnsignedInt)obj->getID() + TheGameLogic->getFrame() ) % 15 == 0 || ai->isWaitingForPath() )
		return false;
	Path *path = ai->getPath();
	if ( path == nullptr )
		return false;
	// (round 24 B 24.3.1, E1) Id_Leaf / ATTACHED: false; the weapon test: the current weapon without the template's +304
	// is not leashed by the path; no weapon: no test; the path's raw nodes (path+16 on, not the optimized ones).
	// CSE_RA3_GUARD_LEASH_WEAPON_OLD=1: as before. (F10 third, round 25 B 25.4.1, E1 + E2) +304 = ChaseWeapon, determined
	// (a Guardian's: false; the war dog's, the war bear's, terror drone's ...: true); CSE_RA3_GUARD_CHASEWEAPON_OLD=1: the
	// flag taken before (CapableOfFollowingWaypoints, +307)
	const Bool leashOld = guardLeashOld();
	if ( !leashOld )
	{
		if ( guardNotLeashed( obj ) )
			return false;
		const Weapon *weapon = obj->getCurrentWeapon();
		const Bool chaseOld = CSE_LOGIC_ENV("CSE_RA3_GUARD_CHASEWEAPON_OLD") && CSE_LOGIC_ENV("CSE_RA3_GUARD_CHASEWEAPON_OLD")[0] == '1';
		if ( weapon != nullptr && !( chaseOld ? RA3WeaponTemplate::of(weapon->getTemplate()).isRA3CapableOfFollowingWaypoints()
			: RA3WeaponTemplate::of(weapon->getTemplate()).isRA3ChaseWeapon() ) )
			return false;
	}
	const Real range = guardRange( obj );
	for ( PathNode *node = path->getFirstNode(); node; node = leashOld ? node->getNextOptimized() : node->getNext() )
	{
		if ( fromGuardPoint2( state, node->getPosition() ) > range * range )
		{
			ai->setCurrentVictim( nullptr );
			return true;
		}
	}
	return false;
}

/// 7F2370 (fsurvey.c, E1; 802BC0's 10 -> 1): the AI's guard area (AI vt+564) and the victim (Alt_or892) not in it
/// (Cell_boundsAt16 85AB60 -> 99AD30: the area itself). Without one (CSE_RA3_SCRIPT_OPS_OLD=1): further than 6FCA80 from the point
Bool guardVictimOutside( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	const AIUpdateInterface *ai = obj->getAI();
	const Object *victim = ai ? ai->getCurrentVictim() : nullptr;
	if ( victim != nullptr && ai->getAreaToGuard() != nullptr )
	{
		ICoord3D at;
		at.x = REAL_TO_INT_FLOOR( victim->getPosition()->x );
		at.y = REAL_TO_INT_FLOOR( victim->getPosition()->y );
		at.z = 0;
		return !ai->getAreaToGuard()->pointInTrigger( at );
	}
	// (7F2370: no area, no) CSE_RA3_GUARD_AREA_NONE_OLD=1: by the range
	const char *opsOld = CSE_LOGIC_ENV("CSE_RA3_SCRIPT_OPS_OLD");
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_GUARD_AREA_NONE_OLD") ) && !( opsOld != nullptr && opsOld[0] == '1' ) )
		return false;
	const Real range = guardRange( obj );
	return victim != nullptr && fromGuardPoint2( state, victim->getPosition() ) > range * range;
}

/// 16 UnitAIGuardPositionState (C55130; enter 7F62C0, update 7F49B0, cleanup 7F73C0, fsurvey.c E1) and 79
/// UnitAIGuardAreaState (C550C0; enter 7F6200, the same update and cleanup): the child from the factory (8370C0 / 802BC0,
/// goal type 0), its point the owner's position (16) or the root's (+44, 79) with no angle, and then (when the AI's
/// vt+592 is false: ours always, no jets here) the owner's angle (+68); the child's default state. Cleanup: the child
/// goes. Then the AI's +552 with that point and 7053A0(owner, 1, 0): ra3GuardFrom. isIdle / isAttack: the
/// child's state's (SageState, as 7F10A0). (F8) 93 AIAggressiveState (C546F0; enter 7F4540, round 15 b2 E1; the same
/// update and cleanup) too: its child 8016A0 at the owner's position, no angle (its enter sets none)
class RA3UnitGuardState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitGuardState, "RA3UnitGuardState" )
public:
	RA3UnitGuardState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return enterChild(); }
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override { releaseChild(); }
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		const Object *obj = getMachineOwner();
		child->setGoalType( 0 );
		child->setGoalPoint( getDef().id == RA3States::GUARD_AREA ? getMachineGoalPosition() : obj->getPosition(), FLT_MAX );
		// CustomSageEngine (rules 4, S-F SM-16; IDA round 34 R34-48, E1: 81DEE0 replaces 79 by C57900 UnitAIDisguiseGuardPositionState,
		// enter 7F62C0, as 16) mode 12's 79 guards where it stands, not the root's goal point.
		// CSE_RA3_DISGUISE_COND_OLD=1: the root's goal point, as before
		if ( getDef().id == RA3States::GUARD_AREA && getDef().origClass != nullptr &&
			strcmp( getDef().origClass, "UnitAIDisguiseGuardPositionState" ) == 0 && RA3Pathfinder::ra3Rules4Game() &&
			!( CSE_LOGIC_ENV("CSE_RA3_DISGUISE_COND_OLD") && CSE_LOGIC_ENV("CSE_RA3_DISGUISE_COND_OLD")[0] == '1' ) )
			child->setGoalPoint( obj->getPosition(), FLT_MAX );
		if ( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( getMachineOwner() ) )
			ai->ra3GuardFrom( *child->getGoalPosition() );
		// (7F62C0: only when the AI's vt+592 is false: 7CC300, a jet's CirclesForAttack (JetAIUpdate's data +99), E1; the others' is 0)
		const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( obj->getAI() );
		if ( getDef().id != RA3States::AGGRESSIVE && !( airStanceRootsOn() && jet != nullptr && jet->friend_ra3CirclesForAttack() ) )
			child->setAngle( obj->getOrientation() );
		// (SG2, MAYADJUST; 7F62C0 writes the child's +124 0, E1 + E2 7F6311) 16 UnitAIGuardPositionState and the classes with
		// its enter (UnitAIDisguiseGuardPositionState: mode 12's 16 / 79; JetAIGuardPositionState too, R38A, none in our tables);
		// not 79 UnitAIGuardAreaState (7F6200) nor 93 (7F4540)
		if ( mayAdjustOn() && ( getDef().id == RA3States::GUARD || ( getDef().origClass != nullptr
			&& strcmp( getDef().origClass, "UnitAIDisguiseGuardPositionState" ) == 0 ) ) )
			child->setFlags( child->getFlags() | CHILD_NO_PICK );
	}
};
RA3UnitGuardState::~RA3UnitGuardState() { }

State *makeGuard( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitGuardState)( machine, def ); }

/// 8370C0's / 802BC0's 1 and 0 (C4FA04 / their tables): 7FDBF0 -> 10
const SageFsm::CondDef GUARD_WAIT_CONDS[] = { { &guardVictim, 10, 0, "victim (7FDBF0)" } };
/// 8370C0's 10 (C5B268): 7FDB60 -> 1, 836700 -> 8
const SageFsm::CondDef GUARD_ATTACK_CONDS[] =
{
	{ &guardTooFar,     1, 0, "too far from the guard point (7FDB60)" },
	{ &guardPathLeaves, 8, 0, "the path leaves the guard range (836700)" },
};
/// 802BC0's 10: 7F2370 -> 1
const SageFsm::CondDef GUARD_AREA_ATTACK_CONDS[] = { { &guardVictimOutside, 1, 0, "victim outside the area (7F2370)" } };

/// 8370C0 GuardPositionStateMachine (state_defs_r20.tsv and its constructor, fsurvey.c, E1; goal type 0; 1 the default).
/// 0 and 8 are idle (7A8B70), 0 also the guard's idle
const SageFsm::StateDef GUARD_POSITION_ROWS[] =
{
	{ 1,  "UnitAIMoveToGuardGoalState", &makeMoveToGoal,   0, 0, 0, GUARD_WAIT_CONDS, 1, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 0,  "UnitAIGuardIdleState",       &makeBusy,         0, 0, 0, GUARD_WAIT_CONDS, 1, nullptr,
		SageFsm::SF_IDLE | SageFsm::SF_GUARD_IDLE },
	{ 10, "UnitAIAttackObjectState",    &makeAttackVictim, (Int)AI_ATTACK_OBJECT, 1, 1, GUARD_ATTACK_CONDS, 2,
		&ATTACK_OBJECT_MACHINE, SageFsm::SF_ATTACK },
	{ 8,  "UnitAITimedIdleState",       &makeTimedIdle,    GUARD_WAIT_FRAMES, 1, 0, nullptr, 0, nullptr, SageFsm::SF_IDLE },
};
const SageFsm::MachineDef GUARD_POSITION_MACHINE =
{
	"GuardPositionStateMachine", 0x8370C0, GUARD_POSITION_ROWS,
	(UnsignedShort)( sizeof(GUARD_POSITION_ROWS) / sizeof(GUARD_POSITION_ROWS[0]) )
};

/// 802BC0 GuardAreaStateMachine (state_defs_r20.tsv, E1; goal type 0; 1 the default)
const SageFsm::StateDef GUARD_AREA_ROWS[] =
{
	{ 1,  "UnitAIMoveToGoalState",   &makeMoveToGoal,   0, 0, 0, GUARD_WAIT_CONDS, 1, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 0,  "UnitAIGuardIdleState",    &makeBusy,         0, 0, 0, GUARD_WAIT_CONDS, 1, nullptr,
		SageFsm::SF_IDLE | SageFsm::SF_GUARD_IDLE },
	{ 10, "UnitAIAttackObjectState", &makeAttackVictim, (Int)AI_ATTACK_OBJECT, 1, 1, GUARD_AREA_ATTACK_CONDS, 1,
		&ATTACK_OBJECT_MACHINE, SageFsm::SF_ATTACK },
};
const SageFsm::MachineDef GUARD_AREA_MACHINE =
{
	"GuardAreaStateMachine", 0x802BC0, GUARD_AREA_ROWS, (UnsignedShort)( sizeof(GUARD_AREA_ROWS) / sizeof(GUARD_AREA_ROWS[0]) )
};

//-------------------------------------------------------------------------------------------------
// Uprising's 80 UnitAIGuardObjectState (ra3ep1_1.0.game 0x846320 makes its child 0x846120, goal type 1: the object guarded).
// Only rauGuardObject starts it: what Yuriko lures (LureObjectsUpdate 0x7FA460)
//-------------------------------------------------------------------------------------------------

/// 0x810D60: the owner's target (0x70E460) within the AI's guard range (vt+0x23C) of the object guarded, and 0x80B710
Bool rauGuardedTargetNear( State *state, const Object *victim )
{
	const Object *guarded = state->getMachineGoalObject();
	const AIUpdateInterface *ai = state->getMachineOwner()->getAI();
	if ( guarded == nullptr || victim == nullptr || ai == nullptr || victim->isEffectivelyDead() )
		return false;
	const Real dx = guarded->getPosition()->x - victim->getPosition()->x, dy = guarded->getPosition()->y - victim->getPosition()->y;
	const Real range = RA3AIUpdateInterface::fromAI(ai)->rauGuardAttackRange();
	return range * range - ( dy * dy + dx * dx ) >= 0.0f;
}
Bool rauGuardVictim( State *state, Int arg )
{
	return guardVictim( state, arg ) && rauGuardedTargetNear( state, state->getMachineOwner()->getAI()->getCurrentVictim() );
}
/// 0x810E10: not 0x810D60, all of it (E2: 0x80B710 too). CSE_RAU_GUARD_TURN_OLD=1: only that it is near
Bool rauGuardVictimGone( State *state, Int arg )
{
	const AIUpdateInterface *ai = state->getMachineOwner()->getAI();
	if ( ai != nullptr && stateOf112( CSE_LOGIC_ENV("CSE_RAU_GUARD_TURN_OLD") ) )
		return !rauGuardVictim( state, arg );
	return ai == nullptr || !rauGuardedTargetNear( state, ai->getCurrentVictim() );
}
/// 0x803CB0: every 5th frame, the object guarded (not IMMOBILE) further than 5 (25, squared) from where 85 last saw it (machine +56)
Bool rauGuardedMoved( State *state, Int arg )
{
	const Object *guarded = state->getMachineGoalObject();
	if ( ( TheGameLogic->getFrame() + (UnsignedInt)state->getMachineOwner()->getID() ) % 5u != 0 )
		return false;
	if ( guarded == nullptr || guarded->isKindOf( KINDOF_IMMOBILE ) )
		return false;
	const SageChildMachine *child = dynamic_cast<const SageChildMachine *>( state->getMachine() );
	if ( child == nullptr )
		return false;
	const Real dx = guarded->getPosition()->x - child->getOffset().x, dy = guarded->getPosition()->y - child->getOffset().y;
	return dx * dx + dy * dy > 25.0f;
}

/// 0x7FB0B0 AIComputeGuardPositionState (enter 0x8006E0): the point is the guarded object's place and the AI's offset turned by its
/// angle, the angle its own, and the AI guards that place (vt+0x228); where it was is kept (the child's offset field: our machine's +56).
/// CSE_RAU_GUARD_TURN_OLD=1: any angle, the AI not told
class RAUComputeGuardPositionState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RAUComputeGuardPositionState, "RAUComputeGuardPositionState" )
public:
	RAUComputeGuardPositionState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		const Object *guarded = getMachineGoalObject();
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		SageChildMachine *child = dynamic_cast<SageChildMachine *>( getMachine() );
		if ( guarded == nullptr || ai == nullptr || child == nullptr )
			return STATE_SUCCESS;	// (0x8006E0 returns -1 always)
		const Coord3D at = *guarded->getPosition(), off = RA3AIUpdateInterface::fromAI(ai)->rauGuardOffset();
		const Real c = DetMath::cos( guarded->getOrientation() ), s = DetMath::sin( guarded->getOrientation() );
		Coord3D to;
		to.x = ( c * off.x - off.y * s ) + at.x;
		to.y = ( off.y * c + s * off.x ) + at.y;
		to.z = off.z + at.z;
		child->setGoalPoint( &to, FLT_MAX );
		if ( stateOf112( CSE_LOGIC_ENV("CSE_RAU_GUARD_TURN_OLD") ) )
		{
			child->setAngle( guarded->getOrientation() );
			RA3AIUpdateInterface::fromAI(ai)->ra3SetGuardPoint( to );
		}
		Coord2D was;
		was.x = at.x;
		was.y = at.y;
		child->setOffset( was );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
};
RAUComputeGuardPositionState::~RAUComputeGuardPositionState() { }
State *makeRAUComputeGuardPosition( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RAUComputeGuardPositionState)( machine, def ); }

/// 0xC6D340 (1 and 0), 0xC6D300 (10)
const SageFsm::CondDef RAU_GUARD_OBJECT_WAIT_CONDS[] =
{
	{ &rauGuardVictim,  10, 0, "victim near what it guards (0x810D60)" },
	{ &rauGuardedMoved, 85, 0, "what it guards moved (0x803CB0)" },
};
const SageFsm::CondDef RAU_GUARD_OBJECT_ATTACK_CONDS[] =
{
	{ &rauGuardVictimGone, 85, 0, "no victim near what it guards (0x810E10)" },
	{ &guardTooFar,        85, 0, "too far from the guard point (0x80B680)" },
	{ &guardPathLeaves,    8,  0, "the path leaves the guard range (0x845EF0)" },
};
/// 0x846120 (goal type 1; 85 the default)
const SageFsm::StateDef RAU_GUARD_OBJECT_ROWS[] =
{
	{ 85, "AIComputeGuardPositionState", &makeRAUComputeGuardPosition, 0, 1, 1, nullptr, 0, nullptr, 0 },
	{ 1,  "UnitAIMoveToGoalState",       &makeMoveToGoal,   0, 0, 0, RAU_GUARD_OBJECT_WAIT_CONDS, 2, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 0,  "UnitAIGuardIdleState",        &makeBusy,         0, 0, 0, RAU_GUARD_OBJECT_WAIT_CONDS, 2, nullptr,
		SageFsm::SF_IDLE | SageFsm::SF_GUARD_IDLE },
	{ 10, "UnitAIAttackObjectState",     &makeAttackVictim, (Int)AI_ATTACK_OBJECT, 85, 8, RAU_GUARD_OBJECT_ATTACK_CONDS, 3,
		&ATTACK_OBJECT_MACHINE, SageFsm::SF_ATTACK },
	{ 8,  "UnitAITimedIdleState",        &makeTimedIdle,    GUARD_WAIT_FRAMES, 85, 0, nullptr, 0, nullptr, SageFsm::SF_IDLE },
};
const SageFsm::MachineDef RAU_GUARD_OBJECT_MACHINE =
{
	"GuardObjectStateMachine", 0x846120, RAU_GUARD_OBJECT_ROWS,
	(UnsignedShort)( sizeof(RAU_GUARD_OBJECT_ROWS) / sizeof(RAU_GUARD_OBJECT_ROWS[0]) )
};
class RAUGuardObjectState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RAUGuardObjectState, "RAUGuardObjectState" )
public:
	RAUGuardObjectState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
};
RAUGuardObjectState::~RAUGuardObjectState() { }
State *makeRAUGuardObject( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RAUGuardObjectState)( machine, def ); }
const SageFsm::StateDef RAU_GUARD_OBJECT_ROOT =
{
	RA3States::GUARD_OBJECT, "UnitAIGuardObjectState", &makeRAUGuardObject, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0,
	&RAU_GUARD_OBJECT_MACHINE, 0
};

/// (F5) mode 7's rows (810BD0, root_callbacks.tsv, success and failure 0): 16 (param AI_GUARD) and 79 (no AIStateType:
/// param -1, unreached). Put into UNIT_ROOT by buildGuardRows
const SageFsm::StateDef GUARD_ROWS[] =
{
	{ ra3Of( AI_GUARD ), "UnitAIGuardPositionState", &makeGuard, (Int)AI_GUARD, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0,
		&GUARD_POSITION_MACHINE, 0 },
	{ RA3States::GUARD_AREA, "UnitAIGuardAreaState", &makeGuard, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0,
		&GUARD_AREA_MACHINE, 0 },
};

//-------------------------------------------------------------------------------------------------
// (rules 4, F9) garrisoned: mode 7's root 77 UnitAIGarrisonedState (child 8205F0 GarrisonedStateMachine). IDA round 20
// C (claude_docs/r20_results_C.md Q5 and the F9 row; fsurvey.c, state_defs_r20.tsv, root_callbacks.tsv, E1). A unit
// that got in (15's success, or 7F2430 "inside the goal") goes to 77 (the original's 15 -> 77; F6 took 0 until now);
// 77 leaves to 0 when it has no container or a dead one (7F25E0). Inside, 0 GarrisonedIdle keeps the unit facing out
// of the container's centre (7F6130); 8204B0 (a victim, a container, and the victim in reach through the container's
// fire port, 81C350) takes it to 10 UnitAIAimFireAtObjectState (F3's 91: turns to aim), which goes back to 0 when the
// target is gone (80DB20), may not be attacked (7F22E0) or is out of reach with the weapon idle (81C520).
// (1) The victim is the target record's (lookRound); (2) 8204B0's fire port: garrisonVictim, garrisonInRange (the whole 81C350: attackInRange, then
// the line of sight as the machine's +125 is 1, and 7FDA80 with the argument; CSE_RA3_GARRISON_LOS_OLD=1: attackInRange only); (3) the original's
// weapon set fires outside the machines at the AI's target; ours is asked by 77's update at the child's victim while it is in 10 (weaponSetFire);
// (4) 802AD0 / 802B20 write the model condition 21 INSIDE_GARRISON; 802B70 gives him a fire point anew (placeAnewIn). Mode 3
// takes these rows too (its own 77 UnitAIHordeGarrisonedState has no child: not ours). Not here, as nothing in our
// engine reaches them: 68 UnitAIPrepareForBoardingState (7F7090: the amphibious transport's beach pick-up, 2000 / 2002 /
// 2005 MoveToGoal, 2001 SetLocomotor, 2003 WaitForOccupants, 2004 DepartBeach) and 81 UnitAICombinedUnitState (813450:
// a unit joined to another, 1 CombinedUnitMoveTo / 0 CombinedUnitIdle, model conditions 419 / 420, AI vt+484): no
// Generals AIStateType and no order of ours starts them. CSE_RA3_GARRISON_OLD=1: no 77, 15 to 0 as F6 had it, as before
//-------------------------------------------------------------------------------------------------

/// (F9) CSE_RA3_GARRISON_OLD=1: no 77, 15's success and 7F2430 to 0 (F6's), as before
Bool garrisonOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GARRISON_OLD") && CSE_LOGIC_ENV("CSE_RA3_GARRISON_OLD")[0] == '1';
	return old;
}

/// (F9 old way 4) CSE_RA3_GARRISON_STATUS_OFF=1: 77 leaves status 21 alone (to tell its share of a change)
Bool garrisonStatusOff()
{
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_GARRISON_STATUS_OFF") && CSE_LOGIC_ENV("CSE_RA3_GARRISON_STATUS_OFF")[0] == '1';
	return off;
}

/// (F9, IDA round 23 B 23.3.2) CSE_RA3_GARRISON_LOS_OLD=1: 8204B0 and 10's 81C520 ask F3's attackInRange only (F9 as
/// prepared before round 23), not the rest of 81C350 (the machine's +125: the line of sight; with the argument 7FDA80)
Bool garrisonLosOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GARRISON_LOS_OLD") && CSE_LOGIC_ENV("CSE_RA3_GARRISON_LOS_OLD")[0] == '1';
	return old;
}

/// (7195A0, E1 + E2) one that has its hook in something (GRAPPLE_UPDATE_ACTIVE: the Apocalypse) sees whatever there is, through a house and a hill too, if it goes
/// on the ground now (AI vt+628, 6EFC10), is IMMOBILE or has no AI: this is asked before its weapon's ATTACK_NEEDS_LINE_OF_SIGHT.
/// CSE_RA3_GRAPPLE_SEES_OLD=1: as anybody else, so what comes between ends the attack, and moving off lets go of the hook
static Bool hookedSeesAll( const Object *obj )
{
	static const Int grappling = ra3Status( "GRAPPLE_UPDATE_ACTIVE" );
	if ( grappling < 0 || !RA3WeaponStatuses::isOn( obj, grappling ) || !stateOf112( CSE_LOGIC_ENV("CSE_RA3_GRAPPLE_SEES_OLD") ) )
		return false;
	const AIUpdateInterface *ai = obj->getAI();
	return obj->isKindOf( KINDOF_IMMOBILE ) || ai == nullptr || ai->isDoingGroundMovement();
}

/// 7F7990 (IDA round 23 B 23.3.1.2, fa23.c E1; 81C350 calls it through 6DD370 without the cache): asked only for a
/// weapon with ATTACK_NEEDS_LINE_OF_SIGHT (the template's +172 bit 4: ours RA3AttackNeedsLineOfSight, F3-3; the owner
/// template's +218 bit 0 and the owner's +128 0x80 also ask it: not ours); a MeleeWeapon (+303) with the heights less
/// than 20 apart: clear (a ContactWeapon +324 too: not here, f3d's range725950obj imports it); else the terrain's line
/// (719630: ours PartitionManager::isClearLineOfSightTerrain; its Pair_callM1 part not ours)
Bool lineOfSightClear( const Object *obj, const Object *target, const Weapon *weapon )
{
	// CustomSageEngine (rules 4, E152 12-05, package 8A: R32-04 (1) / (2), E2; r32_results_A_p3 (6); CSE_RA3_UNIT_LOS_OLD) 7F7990 as the
	// original's: asked for a weapon with the flag (its bit; the owner's CAN_SHOOT_OVER_WALLS or in the air ask it too, but 69FED0
	// finds a weapon without the flag clear then); a MeleeWeapon or ContactWeapon with the heights less than 20 apart: clear; else
	// 719630: an armed owner does not test the terrain there (6F7ED0), 6A3DB0 asks 69FED0 (attackViewBlocker: the terrain at
	// 719D10's ends, the cells) from its position to the target's; 7195A0's skip takes a weapon with the flag only while hooked; 6DD370's cache
	// (maxAge 0 here) not made. =1: the terrain only, as before
	// (E249 12-13, the third cycle's group 2 no. 20 L9: E242-D7) since E242 (LOS_CACHE) the cache is made at the callers
	// (lineOfSightCached: 759DF0 maxAge 4, 81C350 0; 81C350's 0 is the cache with maxAge 0, not "no cache": R49-19 = r49_result_B
	// R49B-15, 6DD370, E1 + E2)
	if ( unitLosNew() )
	{
		if ( weapon == nullptr || target == nullptr || !RA3WeaponTemplate::of(weapon->getTemplate()).isRA3LineOfSightFlag() )
			return true;
		if ( ( RA3WeaponTemplate::of(weapon->getTemplate()).isRA3MeleeWeapon() || RA3WeaponTemplate::of(weapon->getTemplate()).isRA3ContactWeapon() )
			&& fabs( obj->getPosition()->z - target->getPosition()->z ) < 20.0f )
			return true;
		if ( hookedSeesAll( obj ) )
			return true;
		ObjectID blocker = INVALID_ID;
		return !attackViewBlocker( const_cast<Object *>( obj ), *obj->getPosition(), target, *target->getPosition(), &blocker );
	}
	if ( weapon == nullptr || target == nullptr || !RA3WeaponTemplate::of(weapon->getTemplate()).isRA3AttackNeedsLineOfSight() )
		return true;
	if ( RA3WeaponTemplate::of(weapon->getTemplate()).isRA3MeleeWeapon() && fabs( obj->getPosition()->z - target->getPosition()->z ) < 20.0f )
		return true;
	return ThePartitionManager->isClearLineOfSightTerrain( obj, *obj->getPosition(), target, *target->getPosition() );
}

/// CustomSageEngine (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT: R47A-9 / R48A-22 / R47T3-6; CSE_RA3_UNIT_LOS_SHOT_OLD) the switch (unset: the view
/// asked before each fire request, under rules 4 only)
Bool losShotNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_UNIT_LOS_SHOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// CustomSageEngine (rules 4, E242 12-13, the third cycle's group 2 no. 14 L8 LOS_CACHE; R49-19 / R50-36) the switch: unset, the unit's view to a
/// target object goes through the object's two cells (lineOfSightCached), under rules 4 only
Bool losCacheNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LOS_CACHE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// (E242, LOS_CACHE) 759DF0's maxAge: [CE5884] = trunc(0.3 x 15 x G) = 4 (r49_result_B 5-1, the push at 759F83, E2)
static const UnsignedInt LOS_MAXAGE_REQUEST = 4;

/// 6DD370 (round 27 tu27.c, E1; R49-19 = R49B-15): no target -> clear; else the owner's cells (RA3ObjectExtension::losCacheFind): the target's
/// cell with maxAge + its frame >= now -> its result as it is (the frame not moved, the next cell not moved); else 7F7990
/// (lineOfSightClear, the weapon given only to it: a weapon without the flag is clear, and that is what the cell keeps for every weapon)
/// into the target's own cell, or the one +0x254 names when it is in neither, the frame now, +0x254 the other cell (ra3LosCacheStore).
/// Its callers' maxAge (E2): 759DF0 4 (losShotBlocks), 81C350 0 (attackInRange's rest, garrisonInRange: once a frame, the same frame's
/// later callers share it, the unit's moves after it in that frame not seen). Nothing lets a cell go (a dead target's stays till two
/// other targets take the cells). Not here: the original's other callers 817AE0 / 8186D0 / 81B430 (3) and 818330 / 7FBC90 (0) have no
/// counterpart of ours asking the view (not built). Not saved (R50-36: 78F460 never touches the cells, E2), not in the CRC.
/// CSE_RA3_LOS_CACHE_LOG=1: a [loscache] line each call (prints only). CSE_RA3_LOS_CACHE_OLD=1 (or not rules 4): lineOfSightClear, as before
Bool lineOfSightCached( const Object *obj, const Object *target, const Weapon *weapon, UnsignedInt maxAge )
{
	if ( !losCacheNew() || obj == nullptr || target == nullptr )
		return lineOfSightClear( obj, target, weapon );
	static const Bool s_log = getenv( "CSE_RA3_LOS_CACHE_LOG" ) != nullptr && getenv( "CSE_RA3_LOS_CACHE_LOG" )[0] == '1';
	const UnsignedInt now = TheGameLogic->getFrame();
	Int cell = 0;
	RA3ObjectExtension *ext = RA3ObjectExtension::get( obj );
	if ( ext != nullptr && ext->losCacheFind( target->getID(), maxAge, now, cell ) )
	{
		if ( s_log )
			fprintf( stderr, "[loscache] f%u %u %s -> %u %s maxAge %u: cell %d kept (%s)\n", now, (unsigned)obj->getID(),
				obj->getTemplate()->getName().str(), (unsigned)target->getID(), target->getTemplate()->getName().str(), maxAge, cell,
				ext->losCacheClear( cell ) ? "clear" : "blocked" );
		return ext->losCacheClear( cell );
	}
	const Bool clear = lineOfSightClear( obj, target, weapon );
	if ( ext != nullptr )
		ext->losCacheStore( cell, target->getID(), now, clear );
	if ( s_log )
		fprintf( stderr, "[loscache] f%u %u %s -> %u %s maxAge %u: cell %d computed (%s)\n", now, (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (unsigned)target->getID(), target->getTemplate()->getName().str(), maxAge, cell,
			clear ? "clear" : "blocked" );
	return clear;
}

/// (E200, CSE_RA3_UNIT_LOS_SHOT_OLD) 759DF0's object branch (R47A-9, E1 + E2): after its range gate, 6DD370(owner, target, weapon, 0,
/// [CE5884] = 4) -> 7F7990 (lineOfSightClear: the weapon's flag bit, MeleeWeapon / ContactWeapon with the heights less than 20
/// apart, else 719630's terrain and 69FED0's cells: attackViewBlocker); not clear -> 759DF0 0 -> no fire request this frame. A place
/// target is not asked. With CSE_RA3_LOS_CACHE_OLD=1 6DD370's two-slot cache (owner +0x23C, maxAge 4 here) is not made: the view at each request (R47T3-6,
/// E3: in a fight a maxAge-0 caller refreshes it every frame; which one E0, round 49). TRUE: the request is not given
/// (E249 12-13, the third cycle's group 2 no. 20 L9: R49-19 = r49_result_B R49B-15, E1 + E2; [CE5884] = trunc(0.3 x 15 x G) = 4,
/// 759F83, E2) the cache is made since E242 (LOS_CACHE, below), its maxAge 4 the original's (the comment only)
Bool losShotBlocks( const Object *obj, const Object *victim, const Weapon *weapon )
{
	if ( obj == nullptr || victim == nullptr || weapon == nullptr || !losShotNew() )
		return false;
	// (rules 4, E242 12-13, L8 LOS_CACHE: 759F83-759F90 push [CE5884], 0: 6DD370 with its cells, maxAge 4, E2) CSE_RA3_LOS_CACHE_OLD=1:
	// computed at each request, as before
	if ( lineOfSightCached( obj, victim, weapon, LOS_MAXAGE_REQUEST ) )
		return false;
	static const Bool s_losShotLog = getenv( "CSE_RA3_UNIT_LOS_SHOT_LOG" ) != nullptr;
	if ( s_losShotLog || losDiag() )    // (CSE_RA3_UNIT_LOS_SHOT_LOG=1 or CSE_DIAG_LOS: prints only, not a logic switch)
		fprintf( stderr, "[losshot] f%u %u %s -> %u %s: view blocked, no fire request\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (unsigned)victim->getID(), victim->getTemplate()->getName().str() );
	// CustomSageEngine (rules 4, E221 12-12, the third cycle's 10'-a LOS-10-1 (b): R49-19 (b) / R49-15 (4), 6F9100: no request latch (+96) from this
	// frame -> its PreFire -2 the next, E1 + E2; R50T-22 t50e R-c, E3) a PreFire under way is marked: it ends at the next weapon step
	// (Weapon::ra3NoteLosRefused / ra3PreFireStep). CSE_RA3_LOS_PREFIRE_CANCEL_OLD=1: not marked, as before
	RA3Weapon::orNone(weapon).ra3NoteLosRefused( obj );
	return true;
}

/// CustomSageEngine (rules 4, E244 12-13, the third cycle's group 2 no. 19 STOP_CELL_TEST: R50-34 = R50B-19, E1 + E2) the switch: unset, 7FDA80's cell
/// test as the original's 69FCF0 (RA3Pathfinder::ra3GoalFits), under rules 4 only. CSE_RA3_STOP_CELL_TEST_OLD=1: checkDestination, as before
Bool stopCellTestNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STOP_CELL_TEST_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// 7FDA80 (IDA round 23 B, fa23.c E1; 81C350 with its argument): the owner may stop where it is: no AI path (AI+336),
/// or within 10 (3D) of the path's node at +20 (its tail, the goal: R50-34 (a), 69A33A-69A342 / 7FDA9D, E2: ours its last node), or its
/// footprint fits on its own cell: 6AC440 (its cell, layer, half width, parity) -> 6A6E40(..., &a7, a8 = 0) -> 69FCF0 for each cell,
/// "fits and a7 == 0" (a7 always 0 with a8 = 0). (E244 12-13, STOP_CELL_TEST; R50-34 (b), E1 + E2, = round 23's 23.2 reading of 69FCF0,
/// E1 + E2) 69FCF0 as RA3Pathfinder::ra3GoalFits: off the map, a cliff (2), impassable (5 / 6) or an obstacle's cell not the ignored one
/// refuses; then the goal claims: an ally's refuses (a8 = 0: any friend, whatever the template's +216 bit 10), an enemy's or a
/// neutral's only when it stands at its goal (6DD350), cannot be crushed (75CE20 with 2: RA3Push::crushes) and not
/// PATH_THROUGH_INFANTRY against INFANTRY. All of it on the original's cells of 20: RA3Pathfinder::ra3FitsWhereItIs. Only with CSE_RA3_STOP_CELL20_OLD=1
/// on ours of 10 (ra3GoalFits: a cell by its type, no geometry footprint, no HORDE). CSE_RA3_STOP_CELL_TEST_OLD=1 (and rules 3): Generals'
/// checkDestination (RA3Pathfinder::ra3CellFits, as F3-3b's spot test: no cliff, canCrushOrSquish, no PATH_THROUGH_INFANTRY rule).
/// CSE_RA3_STOP_CELL_TEST_LOG=1: a [stopcell] line where the two answers differ (prints only)
Bool mayStopHere( Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	Path *path = ai ? ai->getPath() : nullptr;
	PathNode *node = path ? path->getLastNode() : nullptr;
	if ( node == nullptr || TheAI == nullptr || TheAI->pathfinder() == nullptr )
		return true;
	const Coord3D *p = obj->getPosition();
	const Coord3D *e = node->getPosition();
	if ( ( e->x - p->x ) * ( e->x - p->x ) + ( e->y - p->y ) * ( e->y - p->y ) + ( e->z - p->z ) * ( e->z - p->z ) <= 100.0f )
		return true;
	// (7FDA80 -> 68CE40, 6AC440, 6A6E40, E1) on its cells of 20. CSE_RA3_STOP_CELL20_OLD=1: on ours of 10, as before
	if ( stopCellTestNew() && RA3Pathfinder::get()->ra3Spot20Cells() && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_STOP_CELL20_OLD") ) )
		return RA3Pathfinder::get()->ra3FitsWhereItIs( obj );
	Int radius = 0;
	Bool center = FALSE;
	TheAI->pathfinder()->radiusAndCenterOf( obj, radius, center );
	const Int cx = (Int)( p->x / PATHFIND_CELL_SIZE_F ), cy = (Int)( p->y / PATHFIND_CELL_SIZE_F );
	// (rules 4, E244 12-13, STOP_CELL_TEST: R50-34) 69FCF0's rule (ra3GoalFits); =1: checkDestination (ra3CellFits), as before
	if ( !stopCellTestNew() )
		return RA3Pathfinder::get()->ra3CellFits( obj, cx, cy, obj->getLayer(), radius, center );
	const Bool fits = RA3Pathfinder::get()->ra3GoalFits( obj, cx, cy, obj->getLayer(), radius, center );
	static const Bool s_stopCellLog = getenv( "CSE_RA3_STOP_CELL_TEST_LOG" ) != nullptr && getenv( "CSE_RA3_STOP_CELL_TEST_LOG" )[0] == '1';
	if ( s_stopCellLog )    // (prints only: checkDestination reads, writes nothing)
	{
		const Bool before = RA3Pathfinder::get()->ra3CellFits( obj, cx, cy, obj->getLayer(), radius, center );
		if ( before != fits )
			fprintf( stderr, "[stopcell] f%u %u %s at %.1f %.1f (cell %d %d r %d%s): 69FCF0 %s, checkDestination %s\n", TheGameLogic->getFrame(),
				(unsigned)obj->getID(), obj->getTemplate()->getName().str(), p->x, p->y, cx, cy, radius, center ? " c" : "",
				fits ? "fits" : "refuses", before ? "fits" : "refuses" );
	}
	return fits;
}

/// 81C350 whole (IDA round 23 B 23.3.2, fa23.c E1): F3's attackInRange (Slot_match52, with f3d's anti-mask when that is
/// applied; the 115 veto; 8044E0: ridersReach), then with the machine's +125 (1 from the machines'
/// constructor, round 20 fsurvey.c StateMachine_ctor E1; only 81FB00's wall attack clears it, not in 8205F0) the line of
/// sight (lineOfSightClear) and, with the argument, 7FDA80 (mayStopHere). CSE_RA3_GARRISON_LOS_OLD=1: attackInRange only
Bool garrisonInRange( State *state, Int arg )
{
	LosInRangeF3Only f3Only;	// (E200, 8b-1 UNIT_LOS_SHOT) attackInRange's F3 part here: the rest of 81C350 is below
	if ( !attackInRange( state, arg ) )
		return false;
	if ( garrisonLosOld() )
		return true;
	Object *obj = state->getMachineOwner();
	// (rules 4, E242 12-13, L8 LOS_CACHE: 81C350's 6DD370, maxAge 0) CSE_RA3_LOS_CACHE_OLD=1: computed each time, as before
	return lineOfSightCached( obj, goalOf( state ), obj->getCurrentWeapon(), 0 ) && ( arg == 0 || mayStopHere( obj ) );
}

/// 81C520 for 8205F0's 10 (IDA round 23 B 23.3.2, rescue_81C520.c E1): no weapon or one not busy (6FED50), and not
/// 81C350 (garrisonInRange: the same 81C350 as 8204B0's)
Bool garrisonOutOfRange( State *state, Int arg )
{
	return !weaponBusy( state->getMachineOwner() ) && !garrisonInRange( state, arg );
}

static Bool garrisonedOf112() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_GARRISONED_OLD") ); }

/// (802B70, 802AD0: a container's, vt+8, vt+112: only a garrison has something there) at a fire point anew
static void placeAnewIn( const Object *container, Object *obj )
{
	if ( RA3GarrisonContain *garrison = dynamic_cast<RA3GarrisonContain *>( const_cast<ContainModuleInterface *>( container->getContain() ) ) )
		garrison->placeAnew( obj );
}
/// (744EE0) the outermost of what holds it; nullptr: nothing does
static const Object *outermostOf( const Object *obj )
{
	const Object *outer = obj->getContainedBy();
	while ( outer != nullptr && outer->getContainedBy() != nullptr )
		outer = outer->getContainedBy();
	return outer;
}

/// 7F25E0 (fsurvey.c, E1; root 77 -> 0): no container (744EE0), or a dead one (+1137 bit 0)
Bool notGarrisoned( State *state, Int arg )
{
	const Object *container = garrisonedOf112() ? outermostOf( state->getMachineOwner() ) : state->getMachineOwner()->getContainedBy();
	return container == nullptr || container->isEffectivelyDead();
}

/// 8204B0 (fsurvey.c, E1; 8205F0's 0 -> 10): the owner's victim (Alt_or892: ours lookRound, idle) and its container;
/// the container's template +216 0x1000: 81C350; else the container's slot for it (6FDB00) and, with one, the
/// direction to the victim (2D) against the slot's facing (vt+248(vt+336)): not behind it -> 81C350; without a slot
/// false. The row's argument goes on to 81C350 (garrisonInRange). Whether the container lets him fire is not asked here: his record picks nothing
/// where he may not (837E90 -> 746380). CSE_RA3_GARRISON_PICK_OLD=1: asked
/// (F9 seam, 2026-11-07) CSE_RA3_GARRISON_HOLD_OLD=1: garrisonVictim's look round without the stance's gate
static Bool garrisonHoldOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GARRISON_HOLD_OLD") && CSE_LOGIC_ENV("CSE_RA3_GARRISON_HOLD_OLD")[0] == '1';
	return old;
}

Bool garrisonVictim( State *state, Int arg )
{
	Object *obj = state->getMachineOwner();
	// (F9 seam, 2026-11-07) the look round honours the stance as Generals' idle look does (the mood matrix: HOLD_FIRE
	// ignores all); the original's targeting module takes no target on HOLD_FIRE. lookRound alone does not ask it
	// (8204B0 -> 6FC780, E1) no stance is asked here: on HOLD_FIRE the target record picks nobody (836840), but one an order has given it is shot at.
	// CSE_RA3_GARRISON_STANCE_OLD=1: not that either
	const Bool byStance = !RA3TargetRecord::on() || !stateOf112( CSE_LOGIC_ENV("CSE_RA3_GARRISON_STANCE_OLD") );
	const AIUpdateInterface *ai = obj->getAI();
	if ( byStance && ai != nullptr && !garrisonHoldOld() &&
			( ai->getMoodMatrixActionAdjustment( MM_Action_Idle ) & MAA_Affect_Range_IgnoreAll ) != 0 )
		return false;
	const Object *victim = lookRound( obj, TRUE );
	const Object *container = obj->getContainedBy();
	if ( victim == nullptr || victim->isEffectivelyDead() || container == nullptr )
		return false;
	const ContainModuleInterface *contain = container->getContain();
	const Bool recordAsks = RA3TargetRecord::on() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_GARRISON_PICK_OLD") );
	if ( contain == nullptr || ( !recordAsks && !contain->isPassengerAllowedToFire( obj->getID() ) ) )
		return false;
	// (8204B0) but in a VEHICLE, one at a fire point (vt+336, 6D66B0) shoots only at what is not behind the way that point faces (vt+248, 6E8250), in the
	// plane. CSE_RA3_GARRISON_ARC_OLD=1: at anything in reach, as before
	const Object *outer = garrisonedOf112() ? outermostOf( obj ) : container;		// (744EE0)
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_GARRISON_ARC_OLD") ) && !outer->isKindOf( KINDOF_VEHICLE ) )
		if ( const RA3GarrisonContain *garrison = dynamic_cast<const RA3GarrisonContain *>( outer->getContain() ) )
			if ( const Coord3D *faces = garrison->facingOf( obj ) )
			{
				const Coord3D *from = obj->getPosition(), *to = victim->getPosition();
				if ( faces->x * ( to->x - from->x ) + faces->y * ( to->y - from->y ) < 0.0f )
					return false;
			}
	return garrisonInRange( state, arg );
}

/// 7F6130 (fsurvey.c, E1): the unit's angle away from the container's centre (atan2 of the XY from it; within 0.01 of
/// it, the container's angle)
void faceOutOf( Object *obj, const Object *container )
{
	const Real dx = obj->getPosition()->x - container->getPosition()->x;
	const Real dy = obj->getPosition()->y - container->getPosition()->y;
	if ( dx * dx + dy * dy <= 0.000099999997f )
		obj->setOrientation( container->getOrientation() );
	else
		obj->setOrientation( DETMATH_atan2( dy, dx ) );
}

/// 0 UnitAIGarrisonedIdleState (8205F0's; enter 802B70, update 7F61D0, fsurvey.c E1): with a container, enter and update
/// face out of it (7F6130); both go on (0). Idle (7A8B70: its row's SF_IDLE). The enter first has
/// the container's module (vt+8 -> vt+112) put him at a fire point anew (placeAnewIn)
class RA3GarrisonedIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GarrisonedIdleState, "RA3GarrisonedIdleState" )
public:
	RA3GarrisonedIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( garrisonedOf112() )
			if ( const Object *container = outermostOf( getMachineOwner() ) )
				placeAnewIn( container, getMachineOwner() );
		return update();
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		if ( const Object *container = garrisonedOf112() ? outermostOf( obj ) : obj->getContainedBy() )
			faceOutOf( obj, container );
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override { }
};
RA3GarrisonedIdleState::~RA3GarrisonedIdleState() { }

/// 77 UnitAIGarrisonedState (C55050; enter 802AD0, update 7F49B0, cleanup 802B20, fsurvey.c E1): the child from the
/// factory (8205F0, goal type 0), the model condition 21 INSIDE_GARRISON on, the child's default state. Cleanup: 21 off, the
/// child goes. Ours too (the weapon set's own there): after the child's update, while it is in 10, F3's weaponSetFire at its victim
class RA3UnitGarrisonedState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitGarrisonedState, "RA3UnitGarrisonedState" )
public:
	RA3UnitGarrisonedState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( garrisonedOf112() )
			getMachineOwner()->setModelConditionState( MODELCONDITION_INSIDE_GARRISON );		// (802AD0: the object's +160, its model conditions, bit 21)
		else if ( !garrisonStatusOff() )
			setStatusAt( getMachineOwner(), 21, "SOLD", TRUE );
		return enterChild();
	}
	virtual StateReturnType update() override
	{
		const StateReturnType result = updateChild();
		if ( fireAtItsPoint() )
			return result;
		SageChildMachine *child = getChild();
		if ( child && child->getCurrentStateID() == 10 )
			weaponSetFire( getMachineOwner(), child->goalObject(), nullptr, FALSE );
		return result;
	}
	/// (712DF0) a point it was given comes before any object: its weapons fire there while it is in reach, whichever state its child is in
	Bool fireAtItsPoint()
	{
		Object *obj = getMachineOwner();
		RA3AIUpdateInterface *ai = RA3TargetRecord::passengersKeepPlace() ? RA3AIUpdateInterface::of( obj ) : nullptr;
		const RA3TargetRecord *record = ai != nullptr ? ai->ra3TargetRecord() : nullptr;
		if ( record == nullptr || !record->atPlace() )
			return FALSE;
		const Coord3D at = *record->place();
		if ( obj->getAbleToUseWeaponAgainstTarget( ATTACK_NEW_TARGET, nullptr, &at, CMD_FROM_PLAYER ) == ATTACKRESULT_POSSIBLE )
			weaponSetFire( obj, nullptr, &at, FALSE );
		return TRUE;
	}
	virtual void onExit( StateExitType status ) override
	{
		if ( garrisonedOf112() )
			getMachineOwner()->clearModelConditionState( MODELCONDITION_INSIDE_GARRISON );
		else if ( !garrisonStatusOff() )
			setStatusAt( getMachineOwner(), 21, "SOLD", FALSE );
		Object *obj = getMachineOwner();
		if ( AIUpdateInterface *ai = exitKeepsTarget() ? nullptr : obj->getAI() )		// (802B20)
			ai->setCurrentVictim( nullptr );	// (ours: the victim weaponSetFire gave the AI, as endAttack's)
		releaseChild();
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		SageState::prepareChild( child );
		child->setGoalType( 0 );
	}
};
RA3UnitGarrisonedState::~RA3UnitGarrisonedState() { }

State *makeGarrisoned( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitGarrisonedState)( machine, def ); }
State *makeGarrisonedIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3GarrisonedIdleState)( machine, def ); }

/// root 77's (810BD0, root_callbacks.tsv): 7F25E0 -> 0
const SageFsm::CondDef GARRISON_ROOT_CONDS[] = { { &notGarrisoned, ra3Of( AI_IDLE ), 0, "no container (7F25E0)" } };
/// 8205F0's 0: 8204B0 -> 10
const SageFsm::CondDef GARRISON_IDLE_CONDS[] = { { &garrisonVictim, 10, 0, "victim in reach (8204B0)" } };
/// 8205F0's 10 (round 20 C Q5: three conditions, all -> 0)
const SageFsm::CondDef GARRISON_AIM_CONDS[] =
{
	{ &attackTargetGone, 0, 0, "target gone (80DB20)" },
	{ &attackNotAllowed, 0, 0, "may not attack (7F22E0)" },
	{ &garrisonOutOfRange, 0, 0, "out of range, weapon idle (81C520)" },
};

/// 8205F0 GarrisonedStateMachine (state_defs_r20.tsv, E1; goal type 0; 0 the default)
const SageFsm::StateDef GARRISONED_ROWS[] =
{
	{ 0,  "UnitAIGarrisonedIdleState",  &makeGarrisonedIdle, 0,          0, 0, GARRISON_IDLE_CONDS, 1, nullptr, SageFsm::SF_IDLE },
	{ 10, "UnitAIAimFireAtObjectState", &makeAimFire,        AIM_OBJECT, 0, 0, GARRISON_AIM_CONDS,  3, nullptr, 0 },
};
const SageFsm::MachineDef GARRISONED_MACHINE =
{
	"GarrisonedStateMachine", 0x8205F0, GARRISONED_ROWS, (UnsignedShort)( sizeof(GARRISONED_ROWS) / sizeof(GARRISONED_ROWS[0]) )
};

/// (F9) mode 7's 77 (810BD0, root_callbacks.tsv: success and failure 0; no AIStateType: param -1). Put into UNIT_ROOT by
/// buildGarrisonRows
const SageFsm::StateDef GARRISON_ROW =
{
	RA3States::GARRISONED, "UnitAIGarrisonedState", &makeGarrisoned, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ),
	GARRISON_ROOT_CONDS, 1, &GARRISONED_MACHINE, 0
};

//-------------------------------------------------------------------------------------------------
// 81 UnitAICombinedUnitState (Red Alert 3 7F4F10 / 81FF90 / 7F4F90, child 813450; Command & Conquer 3's 83: 580A79 / 593C69 /
// 580AFA): with the unit it is told to join. 1 the way there (801ED0 / 59B4B4: a move to it that does not see it as an
// obstacle), then 0 being there. Each frame: the other one gone, or another player's: over (it is with none then).
// Not here, as no object of Red Alert 3's or Uprising's combines: the locomotor's +64 bit 3 meanwhile (7F4F10, 7F4F90) and a place by
// CombinedInfoModule (7F4FD0, 820050 -> 6D6D10)
//-------------------------------------------------------------------------------------------------

/// 1 UnitAICombinedUnitMoveToState
class RA3CombinedMoveState : public RA3UnitMoveToGoalState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CombinedMoveState, "RA3CombinedMoveState" )
public:
	RA3CombinedMoveState( StateMachine *machine, const SageFsm::StateDef &def ) : RA3UnitMoveToGoalState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *goal = getMachineGoalObject();
		if ( goal == nullptr )
			return STATE_FAILURE;
		getMachineOwner()->getAI()->ignoreObstacle( goal );
		return RA3UnitMoveToGoalState::onEnter();
	}
	virtual StateReturnType update() override
	{
		if ( RA3CombinedInfoModule::combinedInfoOn() )
		{
			Object *obj = getMachineOwner();
			Object *parent = getMachineGoalObject();
			RA3CombinedInfoModule *info = RA3CombinedInfoModule::of( parent );
			const RA3AIUpdateInterface *parentAI = RA3AIUpdateInterface::of( parent );
			if ( obj != nullptr && parent != nullptr && info != nullptr && parentAI != nullptr )
			{
				const Int idx = parentAI->getCombineChildIndex( obj->getID() );
				if ( idx >= 0 )
				{
					Coord3D dockPos;
					Matrix3D dockMtx;
					const Bool hasDock = info->getDockTransform( (UnsignedInt)idx, &dockPos, &dockMtx );
					if ( TheGameLogic != nullptr && RA3ObjectExtension::creationFrame( obj ) == TheGameLogic->getFrame() )
					{
						if ( hasDock )
						{
							obj->setTransformMatrix( &dockMtx );
							obj->setPosition( &dockPos );
						}
						else
						{
							obj->setPosition( parent->getPosition() );
						}
						return STATE_SUCCESS;
					}
				}
			}
		}
		return RA3UnitMoveToGoalState::update();
	}
	virtual void onExit( StateExitType status ) override
	{
		getMachineOwner()->getAI()->ignoreObstacle( nullptr );
		RA3UnitMoveToGoalState::onExit( status );
	}
};
RA3CombinedMoveState::~RA3CombinedMoveState() { }

/// 0 UnitAICombinedUnitIdleState (801CD0 / 820050 / 801D90; 5870DB / 58CD09 / 587192): UNATTACKABLE and not to be hurt, where
/// the other one is. One its weapon takes for it (CombinedAttackObjectFilter) within reach: off to fight it
class RA3CombinedIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CombinedIdleState, "RA3CombinedIdleState" )
public:
	RA3CombinedIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *parent = getMachineGoalObject();
		if ( parent == nullptr )
			return STATE_FAILURE;
		Object *obj = getMachineOwner();
		untouchable( obj, TRUE );
		RA3WeaponStatuses::set( obj, "COMBINED_CHILD", TRUE );
		RA3WeaponStatuses::set( parent, "COMBINED_PARENT", TRUE );
		obj->setModelConditionState( MODELCONDITION_COMBINED_CHILD );
		parent->setModelConditionState( MODELCONDITION_COMBINED_PARENT );
		RA3WeaponStatuses::set( obj, "COMBINED_ATTACHED", TRUE );
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		const Object *parent = getMachineGoalObject();
		if ( parent == nullptr )
			return STATE_FAILURE;
		const Weapon *weapon = obj->getCurrentWeapon();
		const RA3ObjectFilter *takes = weapon ? RA3WeaponTemplate::of( weapon->getTemplate() ).getCombinedAttackFilter() : nullptr;
		if ( takes != nullptr )
		{
			const Object *victim = lookRound( obj, TRUE );
			if ( victim != nullptr && takes->matches( victim, obj ) && reachesFromHere( obj, weapon, victim ) )	// (820050)
			{
				RA3AIUpdateInterface::of( obj )->combinedAttack( victim->getID() );
				return STATE_FAILURE;
			}
		}
		const Coord3D *at = parent->getPosition(), *is = obj->getPosition();
		Coord3D dockPos;
		Matrix3D dockMtx;
		if ( RA3CombinedInfoModule::combinedInfoOn() )
		{
			RA3CombinedInfoModule *info = RA3CombinedInfoModule::of( parent );
			const RA3AIUpdateInterface *parentAI = RA3AIUpdateInterface::of( parent );
			if ( info != nullptr && parentAI != nullptr )
			{
				const Int idx = parentAI->getCombineChildIndex( obj->getID() );
				if ( idx >= 0 && info->getDockTransform( (UnsignedInt)idx, &dockPos, &dockMtx ) )
				{
					obj->setTransformMatrix( &dockMtx );
					at = &dockPos;
				}
			}
		}
		if ( at->x != is->x || at->y != is->y || at->z != is->z )
			obj->setPosition( at );
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		untouchable( obj, FALSE );
		obj->clearModelConditionState( MODELCONDITION_COMBINED_CHILD );
		RA3WeaponStatuses::set( obj, "COMBINED_ATTACHED", FALSE );
		// (EXITING_COMBINED: for a second)
		static const Int exiting = RA3WeaponStatuses::statusIndex( "EXITING_COMBINED" );
		const UnsignedInt now = TheGameLogic->getFrame();
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		if ( !RA3AIUpdateInterface::ra3TimedStatusesOn() )
			RA3WeaponStatuses::setTimedStatus( obj, exiting, now, now + LOGICFRAMES_PER_SECOND );
		else if ( ai != nullptr )
			ai->ra3StatusFor( "EXITING_COMBINED", LOGICFRAMES_PER_SECOND );
		if ( Object *parent = getMachineGoalObject() )
			parent->clearModelConditionState( MODELCONDITION_COMBINED_PARENT );
	}
private:
	static void untouchable( Object *obj, Bool on )
	{
		RA3WeaponStatuses::set( obj, "UNATTACKABLE", on );
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ), on );	// (ours of that)
		obj->getBodyModule()->setIndestructible( on );
	}
};
RA3CombinedIdleState::~RA3CombinedIdleState() { }

/// 81
class RA3UnitCombinedState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitCombinedState, "RA3UnitCombinedState" )
public:
	RA3UnitCombinedState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		const StateReturnType result = getMachineGoalObject() ? enterChild() : STATE_FAILURE;
		if ( result == STATE_FAILURE )
			RA3AIUpdateInterface::of( getMachineOwner() )->uncombine();
		return result;
	}
	virtual StateReturnType update() override
	{
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( getMachineOwner() );
		const Object *parent = TheGameLogic->findObjectByID( ai->getCombineParent() );
		if ( parent == nullptr )
			return STATE_FAILURE;
		if ( parent->getControllingPlayer() != getMachineOwner()->getControllingPlayer() )
		{
			ai->uncombine();
			return STATE_FAILURE;
		}
		return updateChild();
	}
	virtual void onExit( StateExitType status ) override { releaseChild(); }
};
RA3UnitCombinedState::~RA3UnitCombinedState() { }

State *makeCombined( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitCombinedState)( machine, def ); }
State *makeCombinedMove( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3CombinedMoveState)( machine, def ); }
State *makeCombinedIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3CombinedIdleState)( machine, def ); }

/// 813450 AICombinedUnitStateMachine (state_defs: 1 first, so the default)
const SageFsm::StateDef COMBINED_ROWS[] =
{
	{ 1, "UnitAICombinedUnitMoveToState", &makeCombinedMove, 0, 0, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 0, "UnitAICombinedUnitIdleState",   &makeCombinedIdle, 0, EXIT_MACHINE_WITH_FAILURE, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef COMBINED_MACHINE =
{
	"AICombinedUnitStateMachine", 0x813450, COMBINED_ROWS, (UnsignedShort)( sizeof(COMBINED_ROWS) / sizeof(COMBINED_ROWS[0]) )
};
const SageFsm::StateDef COMBINED_ROW =
{
	RA3States::COMBINED_UNIT, "UnitAICombinedUnitState", &makeCombined, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ),
	nullptr, 0, &COMBINED_MACHINE, 0
};

//-------------------------------------------------------------------------------------------------
// (rules 4, F8) the stances' roots: mode 7's 93 AIAggressiveState (child 8016A0 AggressiveStateMachine), 94
// UnitAIHoldGroundState (child 820760 HoldGroundStateMachine) and 95 UnitAIHoldFireState (no child), where an idle unit
// goes on its stance (0's 7F23C0(1 / 2 / 3): IDLE_CONDS) as on GUARD to 16 (F5). IDA: the rows state_defs_r20.tsv and
// root_callbacks.tsv (E1); the enters 7F4540 / 7F6380 / 7EED50 (round 15 functions, E1); 820700 (fsurvey.c, E1); isIdle
// (round 21 B: 95 is 7A8B70 "return 1", 93 / 94 ask the child, 7F10A0; E2). 93 and 94 (update 7F49B0, cleanup 7F73C0, as
// 16): the child from the factory (goal type 0) at the owner's position with no angle, AI vt+552(point) and 7053A0(owner,
// 1, 0) (ra3GuardFrom), the child's default state (0). 8016A0: 0 UnitAIGuardIdleState (7FDBF0 -> 10: F5's guardVictim)
// and 10 UnitAIAttackObjectState (the nested attack, goal type 0; success and failure 0: no way back to a point). 820760:
// 0 UnitAIGuardIdleState (820700 -> 10: 7FDBF0, then the owner's weapon busy (6FED50) or the victim in reach (81C350
// whole: F9's garrisonInRange)) and 10 UnitAIAimFireAtObjectState (F3's 91: turns to aim, never moves), back to 0 on the
// three conditions of 8205F0's 10 (80DB20, 7F22E0, 81C520: the same functions). 95 (enter 7EED50, update 8805C0, exit
// 5FF8A0, cleanup 5B8550): 7053A0(owner, 0, 1) (the targeting module and the weapon set off; ours the mood matrix, which
// gives HOLD_FIRE no target) and nothing else; idle (its row's SF_IDLE). 94 fires as 77 (after the child's update, while it is in 10, weaponSetFire
// at its victim; the original's weapon set fires outside the machines); the victim is the target record's (lookRound); the place it stands on is
// claimed by the root's 0 as that begins (7EEE50). A stance change resets a unit in its stance root too (ra3OrderStance), and
// fix 1's no-chase rule (attackMayNotChase) and the turret's idle look (TurretAI::friend_checkForIdleMoodTarget, its
// stand-in for the idle's look round) stand aside once the stance root is native (not on GUARD: 16's leash has F5's
// gaps, RA3AIUpdateInterface::ra3StanceRootNative). Not here: mode 12's Disguise*
// roots (811490 / 827510 / 837850 / 7F55A0, the spy's). CSE_RA3_STANCE_ROOTS_OLD=1: no 93 / 94 / 95 (on those stances the
// idle stays in 0 with Generals' look round, and fix 1's rule holds for every stance), as before
//-------------------------------------------------------------------------------------------------

/// (F8) CSE_RA3_STANCE_ROOTS_OLD=1: no 93 / 94 / 95 (buildStanceRows) and fix 1's no-chase rule for every stance, as before
Bool stanceRootsOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_STANCE_ROOTS_OLD") && CSE_LOGIC_ENV("CSE_RA3_STANCE_ROOTS_OLD")[0] == '1';
	return old;
}

/// 820700 (fsurvey.c, E1; 820760's 0 -> 10): 7FDBF0 (guardVictim), then the owner's current weapon busy (Id_or892(-1),
/// 6FED50: weaponBusy) or the victim in reach (81C350 with the row's argument: garrisonInRange)
Bool holdGroundVictim( State *state, Int arg )
{
	if ( !guardVictim( state, arg ) )
		return false;
	return weaponBusy( state->getMachineOwner() ) || garrisonInRange( state, arg );
}

/// (6FB400) the standing unit's claim: the original claims the cells of a unit that stands still on each update
/// (755F70, outside the machines); ours is the pathfinder's goal cell, which Generals' idle sets to where the unit stands
/// on its first update (AIIdleState::doInitIdleState). A unit that goes on from 0 to a stance root in the same frame never
/// runs that update, so 95 and the 0 of 8016A0 / 820760 set it on their enter as the idle's would (the position, put on
/// the cell's goal position in the first two frames): a moving friend's planner then sees it standing and asks it to
/// give way (t12_park: the parked Hammers on HOLD_FIRE)
static void standHere( Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr || !ai->isDoingGroundMovement() )
		return;
	Coord3D goalPos = *obj->getPosition();
	if ( !( goalPos.x || goalPos.y || goalPos.z ) )
		return;
	TheAI->pathfinder()->updateGoal( obj, &goalPos, obj->getLayer() );
	const RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor();
	// (6FB400, E1: the place claimed and nothing more)
	if ( !RA3Pathfinder::ra3IdleClaimOn() && !( loco != nullptr && loco->isUltraAccurate() ) && TheAI->pathfinder()->goalPosition( obj, &goalPos ) )
	{
		if ( TheGameLogic->getFrame() <= 1 )
			obj->setPosition( &goalPos );
		TheAI->pathfinder()->updateGoal( obj, &goalPos, obj->getLayer() );
	}
}

/// (rules 4, round 25 D (d) d3, E1: 7053A0) 7053A0(owner, autoOn, attackMoveToo): autoOn 0 clears the AI's victim and every
/// turret's target, command or automatic alike (95 is entered with none given), and stops the idle looking (attack-move
/// looks all the same); 1 lets it look again. Ours: the clearing; the looking is the mood matrix's, which gives HOLD_FIRE
/// no target (that is the stop and the restart: autoOn 1, 93 / 16 / 79 / 94's enter, has nothing to do).
/// CSE_RA3_HOLDFIRE_ACQUIRE_OLD=1: not called
static void ra3TargetAcquire( Object *obj, Bool autoOn, Bool attackMoveToo )
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_HOLDFIRE_ACQUIRE_OLD") && CSE_LOGIC_ENV("CSE_RA3_HOLDFIRE_ACQUIRE_OLD")[0] == '1';
	AIUpdateInterface *ai = obj->getAI();
	if ( old || ai == nullptr )
		return;
	if ( RA3AIUpdateInterface *its = RA3AIUpdateInterface::of( obj ) )
		its->ra3OpenTargetRecords( autoOn, attackMoveToo );	// (836840)
	if ( autoOn )
		return;
	ai->setCurrentVictim( nullptr );
	for ( Int t = 0; t < MAX_TURRETS; ++t )
		ai->setTurretTargetObject( (WhichTurretType)t, nullptr, FALSE );
	if ( RA3Weapon::ra3AbilityPostTargetExactOn() )
		RA3AIUpdateInterface::fromAI(ai)->ra3SetSlotTurretTargets( nullptr, FALSE );
}

/// 95 UnitAIHoldFireState (enter 7EED50: 7053A0(owner, 0, 1), ra3TargetAcquire; update 8805C0) and the 0
/// UnitAIGuardIdleState of 8016A0 / 820760 (8805C0 / 8805C0): nothing more, as 42's class
class RA3StanceIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StanceIdleState, "RA3StanceIdleState" )
public:
	RA3StanceIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( getDef().id == RA3States::HOLD_FIRE )
			ra3TargetAcquire( getMachineOwner(), FALSE, TRUE );	// (r25 D (d) d3: 7EED50's 7053A0(owner, 0, 1))
		// (7EED50, 8805C0, E1: no place is claimed here; the root's 0 has done it as it began, 7EEE50) CSE_RA3_STANCE_STAND_OLD=1: claimed
		if ( !RA3Pathfinder::ra3MoveEndClaimOn() || !stateOf112( CSE_LOGIC_ENV("CSE_RA3_STANCE_STAND_OLD") ) )
			standHere( getMachineOwner() );
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3StanceIdleState::~RA3StanceIdleState() { }

State *makeStanceIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3StanceIdleState)( machine, def ); }

/// 94 UnitAIHoldGroundState (C551A0; enter 7F6380, update 7F49B0, cleanup 7F73C0): the child 820760 (goal type 0) at the
/// owner's position, no angle; the child's default state. Ours too (F9's old way 3): after the child's update, while it
/// is in 10, F3's weaponSetFire at its victim; the cleanup also leaves the AI no victim (the one weaponSetFire gave it)
class RA3UnitHoldGroundState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitHoldGroundState, "RA3UnitHoldGroundState" )
public:
	RA3UnitHoldGroundState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return enterChild(); }
	virtual StateReturnType update() override
	{
		const StateReturnType result = updateChild();
		SageChildMachine *child = getChild();
		if ( child && child->getCurrentStateID() == 10 )
			weaponSetFire( getMachineOwner(), child->goalObject(), nullptr, FALSE );
		return result;
	}
	virtual void onExit( StateExitType status ) override
	{
		if ( AIUpdateInterface *ai = exitKeepsTarget() ? nullptr : getMachineOwner()->getAI() )		// (7F73C0)
		{
			ai->setCurrentVictim( nullptr );
			if ( TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() )
			{
				const char *stopOld = CSE_LOGIC_ENV( "CSE_RA3_DEFENSE_STOP_CLEAR_OLD" );
				if ( !( stopOld != nullptr && stopOld[0] == '1' ) )
				{
					for ( Int i = 0; i < MAX_TURRETS; ++i )
						ai->setTurretTargetObject( (WhichTurretType)i, nullptr, FALSE );
					RA3AIUpdateInterface::fromAI(ai)->ra3SetSlotTurretTargets( nullptr, FALSE );
				}
			}
		}
		releaseChild();
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		child->setGoalType( 0 );
		child->setGoalPoint( getMachineOwner()->getPosition(), FLT_MAX );
		if ( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( getMachineOwner() ) )	// (7F6380)
			ai->ra3GuardFrom( *getMachineOwner()->getPosition() );
	}
};
RA3UnitHoldGroundState::~RA3UnitHoldGroundState() { }

State *makeHoldGround( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitHoldGroundState)( machine, def ); }

/// 820760's 0: 820700 -> 10
const SageFsm::CondDef HOLD_GROUND_IDLE_CONDS[] = { { &holdGroundVictim, 10, 0, "victim, weapon busy or in reach (820700)" } };

/// 8016A0 AggressiveStateMachine (state_defs_r20.tsv, E1; goal type 0; 0 the default)
const SageFsm::StateDef AGGRESSIVE_ROWS[] =
{
	{ 0,  "UnitAIGuardIdleState",    &makeStanceIdle,   0, 0, 0, GUARD_WAIT_CONDS, 1, nullptr,
		SageFsm::SF_IDLE | SageFsm::SF_GUARD_IDLE },
	{ 10, "UnitAIAttackObjectState", &makeAttackVictim, (Int)AI_ATTACK_OBJECT, 0, 0, nullptr, 0,
		&ATTACK_OBJECT_MACHINE, SageFsm::SF_ATTACK },
};
const SageFsm::MachineDef AGGRESSIVE_MACHINE =
{
	"AggressiveStateMachine", 0x8016A0, AGGRESSIVE_ROWS, (UnsignedShort)( sizeof(AGGRESSIVE_ROWS) / sizeof(AGGRESSIVE_ROWS[0]) )
};

/// 820760 HoldGroundStateMachine (state_defs_r20.tsv, E1; goal type 0; 0 the default)
const SageFsm::StateDef HOLD_GROUND_ROWS[] =
{
	{ 0,  "UnitAIGuardIdleState",       &makeStanceIdle, 0,       0, 0, HOLD_GROUND_IDLE_CONDS, 1, nullptr,
		SageFsm::SF_IDLE | SageFsm::SF_GUARD_IDLE },
	{ 10, "UnitAIAimFireAtObjectState", &makeAimFire, AIM_OBJECT, 0, 0, GARRISON_AIM_CONDS,     3, nullptr, 0 },
};
const SageFsm::MachineDef HOLD_GROUND_MACHINE =
{
	"HoldGroundStateMachine", 0x820760, HOLD_GROUND_ROWS,
	(UnsignedShort)( sizeof(HOLD_GROUND_ROWS) / sizeof(HOLD_GROUND_ROWS[0]) )
};

/// (F8) mode 7's 93 / 94 / 95 (810BD0, root_callbacks.tsv: success and failure 0, no conditions; no AIStateType: param
/// -1). Put into UNIT_ROOT by buildStanceRows
const SageFsm::StateDef STANCE_ROWS[] =
{
	{ RA3States::AGGRESSIVE,  "AIAggressiveState",     &makeGuard,      -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0,
		&AGGRESSIVE_MACHINE, 0 },
	{ RA3States::HOLD_GROUND, "UnitAIHoldGroundState", &makeHoldGround, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0,
		&HOLD_GROUND_MACHINE, 0 },
	{ RA3States::HOLD_FIRE,   "UnitAIHoldFireState",   &makeStanceIdle, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0,
		nullptr, SageFsm::SF_IDLE },
};

//-------------------------------------------------------------------------------------------------
// (rules 4, F11) the ore miners' loop: modes 9 OreMinerStateMachine (80FD40) and 10 OreMinerOffensiveStateMachine
// (810170), IDA round 20 C 20.10 (claude_docs/r20_results_C.md: 103 / 103 callbacks and conditions E1; the pseudo-code
// ida_exports_round20/.../20261105T041536Z_b1234/fminer.c, the rows state_defs_r20.tsv and root_callbacks.tsv, E1):
// 2000 UnitAILocateNodeState -> 105 UnitAIDockWithNodeState (child 801070 DockWithNodeStateMachine) -> 2001
// UnitAILocateRefineryState -> 14 UnitAIDeliverOreState (child 800A80 DeliverOreStateMachine) -> 2000 again; 2002 /
// 2003 UnitAITimedIdleState wait, then try again. The original's ore node and refinery keep a dock (the goal's +916:
// three bones, 0 enter, 1 dock, 2 exit, and a line of waiting bones 1000 + i; 6D4DE0 takes a bone, 6D4EF0 the best one,
// 6D4D40 its place). Ours (stand-in, R6.1): the ore mine and the refinery are the engine's supply warehouse and supply
// centre, whose DockUpdateInterface keeps the line (its approach positions) and the one docker inside (its active
// docker): bone 0 / 1 / 2 = its enter / dock / exit position, 1000 + i = approach position i; the miner's bone (the
// original's miner+924+28) is the child machine's cursor. The load and the unload are the docks' action() as
// AIDockProcessDockState calls it (the crane, the turntable and the amounts: R6.1). The miner's AI is a SageMachine
// only with this (SITE_SUPPLY_TRUCK); SupplyTruckAIUpdate's brain then stands aside. CSE_RA3_MINER_OLD=1: none of it.
//-------------------------------------------------------------------------------------------------

/// (F11) CSE_RA3_MINER_OLD=1: the miners keep Generals' AIStateMachine and SupplyTruckAIUpdate's brain (no SageMachine
/// at SITE_SUPPLY_TRUCK), as before
Bool minerOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_MINER_OLD") && CSE_LOGIC_ENV("CSE_RA3_MINER_OLD")[0] == '1';
	return old;
}

/// (F11 follow-up) CSE_RA3_MINER_WAIT30_OLD=1: 2002 / 2003 wait 30 frames (F11's guess), as before
Bool minerWait30Old()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_MINER_WAIT30_OLD") && CSE_LOGIC_ENV("CSE_RA3_MINER_WAIT30_OLD")[0] == '1';
	return old;
}

/// (F11 follow-up) CSE_RA3_MINER_DIRECT_OLD=1: DockCanGoDirect succeeds only for the dock's active docker (F11's), as
/// before
Bool minerDirectOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_MINER_DIRECT_OLD") && CSE_LOGIC_ENV("CSE_RA3_MINER_DIRECT_OLD")[0] == '1';
	return old;
}

/// (rules 4, the dock package W1) CSE_RA3_DOCK_PLACEMENT_OLD=1: DockCanGoDirect without 81F0F0's assisted-placement
/// branches, as before
Bool dockPlacementOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_DOCK_PLACEMENT_OLD") && CSE_LOGIC_ENV("CSE_RA3_DOCK_PLACEMENT_OLD")[0] == '1';
	return old;
}

/// (rules 4, M3 / MR-5; IDA round 38 R38-09, 6D4EF0 bone38.c 4-133, 7F3E40 r32 ms32.c 689-732, E1) CSE_RA3_DOCK_BESTBONE_OLD=1
/// (and rules 2 / 3): GetBestBone gives the enter bone only to the dock's active docker, as before
Bool dockBestBoneOld()
{
	return !RA3Pathfinder::ra3Rules4Game() || ( CSE_LOGIC_ENV("CSE_RA3_DOCK_BESTBONE_OLD") && CSE_LOGIC_ENV("CSE_RA3_DOCK_BESTBONE_OLD")[0] == '1' );
}

/// (rules 4, T22C-5 = R39B-28, E1 + E3: t22c node 971, 986 / 1029; the user 11-27: the original's bug copied) 81F0F0 registers
/// nothing, 6D4DE0 (UpdateNode) takes the bone whoever held it. CSE_RA3_DOCK_REGISTER_OLD=1 (and rules 2 / 3): the dock claimed
/// as the direct move is chosen (and at the entry, M3b), as before
static Bool dockRegisterOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !( CSE_LOGIC_ENV("CSE_RA3_DOCK_REGISTER_OLD") && CSE_LOGIC_ENV("CSE_RA3_DOCK_REGISTER_OLD")[0] == '1' );
}

/// (rules 4, M4 / MR-7; IDA round 38 R38-10, 812D10 / 72CE80 node38.c, E1 + E2) CSE_RA3_LOCATENODE_OLD=1 (and rules 2 / 3):
/// 2000 LocateNode by ResourceGatheringManager::findBestSupplyWarehouse, as before
Bool locateNodeOld()
{
	return !RA3Pathfinder::ra3Rules4Game() || ( CSE_LOGIC_ENV("CSE_RA3_LOCATENODE_OLD") && CSE_LOGIC_ENV("CSE_RA3_LOCATENODE_OLD")[0] == '1' );
}

/// (the dock package W1) an object's assisted-placement spot: its transform applied to the offset times scale (81F0F0)
static Coord3D placementSpot( const Object *obj, const Coord3D &offset, Real scale )
{
	const Matrix3D *m = obj->getTransformMatrix();
	const Vector3 in( offset.x * scale, offset.y * scale, offset.z * scale );
	Vector3 out;
	Matrix3D::Transform_Vector( *m, in, &out );
	Coord3D r;
	r.set( out.X, out.Y, out.Z );
	return r;
}

/// (the dock package W1) 81F0F0's two assisted-placement branches (r20 fminer.c 1108-1258, E1; T4 section 4 (4): 7 of 7
/// as the original went, E3): the goal with AssistedPlacementInfoBehavior (an ore node): P its transform times 0.66 x
/// SuggestedOffset; fails when |P - miner|^2 (3D) > 1600 and ((P - miner).(goal - miner) >= 0 or |P - miner|^2 > 4000);
/// else the goal with AssistedPlacementBehavior (a refinery): the node the miner remembers (its SageMachine's, 7EDEC0's)
/// still there with AssistedPlacementInfoBehavior: fails when |its transform times SuggestedOffset - the goal|^2 > 1600;
/// no node remembered, gone or without the module: no failure
static Bool dockPlacementFails( Object *miner, const Object *goal, DockUpdateInterface * /*dock*/ )
{
	Coord3D offset;
	const Coord3D *m = miner->getPosition();
	const Coord3D *g = goal->getPosition();
	const RA3QueueDockBehavior *qDock = goal ? RA3QueueDockBehavior::of( goal ) : nullptr;
	if ( qDock && qDock->getPlacementOffset( offset ) )
	{
		const Coord3D p = placementSpot( goal, offset, 0.66f );
		const Real dx = p.x - m->x, dy = p.y - m->y, dz = p.z - m->z;
		const Real d2 = dx * dx + dy * dy + dz * dz;
		const Real dot = dx * ( g->x - m->x ) + dy * ( g->y - m->y ) + dz * ( g->z - m->z );
		return d2 > 1600.0f && ( dot >= 0.0f || d2 > 4000.0f );
	}
	if ( qDock && qDock->hasAssistedPlacement() )
	{
		AIUpdateInterface *ai = miner->getAI();
		const SageMachine *root = ai ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
		Object *node = root && root->getRA3OreNode() != INVALID_ID ? TheGameLogic->findObjectByID( root->getRA3OreNode() ) : nullptr;
		const RA3QueueDockBehavior *nodeDock = node ? RA3QueueDockBehavior::of( node ) : nullptr;
		if ( nodeDock && nodeDock->getPlacementOffset( offset ) )
		{
			const Coord3D s = placementSpot( node, offset, 1.0f );
			const Real dx = s.x - g->x, dy = s.y - g->y, dz = s.z - g->z;
			return dx * dx + dy * dy + dz * dz > 1600.0f;
		}
	}
	return FALSE;
}

/// the miner's places at a dock (RA3QueueDockBehavior's)
enum { BONE_ENTER = 0, BONE_DOCK = 1, BONE_EXIT = 2, BONE_LINE = 1000 };

/// (6112F0, +916) the dock of the state's machine's goal
RA3QueueDockBehavior *goalQueueDock( State *state )
{
	return RA3QueueDockBehavior::of( state->getMachineGoalObject() );
}

/// (F11) 7ED9D0 (fminer.c 174-200, 6EA2A0 201-243, E1): the miner module's (miner+924) status validation (its +24: the
/// statuses that must be on and those that must be off, against the object's +128) fails: true (-> 0, the idle state).
/// Ours: the miner's ObjectStatusValidation (SupplyTruckAIUpdate's forbidden statuses, R6.1) keeps it from work
/// (isAvailableForSupplying false)
Bool minerBlocked( State *state, Int arg )
{
	const AIUpdateInterface *ai = state->getMachineOwner()->getAI();
	const SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	// CustomSageEngine (rules 4, R40D-10 / EX2-1; r40 D-cont 7.2, E1: 7ED9D0 -> 6EA2A0 reads the object's status words, +0x80, against the
	// module data's +24 masks then and there) the forbidding statuses as they are now, not as SupplyTruckAIUpdate::update latched
	// them at its last update (m_ra3Suspended). The data's ObjectStatusValidation has only ForbiddenStatus (the Soviet / Japanese
	// miners' GENERIC_TOGGLE_STATE, E2). CSE_RA3_MINER_COND_NOW_OLD=1: the latch, as before
	if ( truck != nullptr && RA3Pathfinder::ra3Rules4Game() &&
	     !( CSE_LOGIC_ENV("CSE_RA3_MINER_COND_NOW_OLD") && CSE_LOGIC_ENV("CSE_RA3_MINER_COND_NOW_OLD")[0] == '1' ) )
		if ( const RA3OreMinerBehavior *om = RA3OreMinerBehavior::of( state->getMachineOwner() ) )
			return om->isForbiddenNow();
	return truck != nullptr && !truck->isAvailableForSupplying();
}

/// CSE_RA3_QUEUE_DOCK_OLD=1 (RA3FsmTableDockOld.inl)
Bool goalBlockedOld( State *state );
Bool bestBoneChangedOld( State *state );
Bool dockIgnoreOld();

/// (7FDF80, E1) there is a goal and the miner cannot get to it (6AFFC0), or the goal is under an EMP (its disabled word's bit 2)
Bool goalBlocked( State *state, Int arg )
{
	if ( RA3QueueDockBehavior::isOld() )
		return goalBlockedOld( state );
	const Object *goal = state->getMachineGoalObject();
	return goal != nullptr && ( goal->isDisabledByType( DISABLED_EMP ) || ( RA3Pathfinder::ra3ObjectReachOn() && goal->getContain() == nullptr &&
		!RA3Pathfinder::get()->ra3ObjectReach( state->getMachineOwner(), goal ) ) );
}

/// (7F2460, E1) the best place at the goal's dock (6D4EF0) is not the one it goes to any more
Bool bestBoneChanged( State *state, Int arg )
{
	if ( RA3QueueDockBehavior::isOld() )
		return bestBoneChangedOld( state );
	RA3QueueDockBehavior *dock = goalQueueDock( state );
	return dock != nullptr && dock->bestPlace( state->getMachineOwner()->getID() ) != (UnsignedInt)childOf( state )->getCursor();
}

/// (7FDFD0, E1) the refinery is dead: -> 2014
Bool refineryTakesMiner( State *state, Int arg )
{
	const Object *goal = state->getMachineGoalObject();
	return !RA3QueueDockBehavior::isOld() && goal != nullptr && goal->isEffectivelyDead()
		&& RA3GameObjectTemplate::isNamedKindOf( goal->getTemplate(), "REFINERY" );
}

/// (812D10, E1) the objects within 10000 on the ground, nearest first, alive and not the miner: the first with an ore node's module
/// it can find a way to (6AFF90) whose user of the last 30 seconds (72CE80) is nobody or no ally of it (its own player's are); else the
/// first of them
static Object *ra3SearchNode( Object *miner )
{
	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &alive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( miner->getPosition(), 10000.0f, FROM_CENTER_2D,
		filters, ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder hold( iter );
	Object *fallback = nullptr;
	for ( Object *o = iter->first(); o != nullptr; o = iter->next() )
	{
		RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of( o );
		if ( oreNode == nullptr )
			continue;
		if ( RA3Pathfinder::ra3ObjectReachOn() && RA3Pathfinder::get()->ra3ObjectFindChain( miner, o ) == 1 )
			continue;
		const Object *user = oreNode->ra3RecentUser();
		if ( user == nullptr || miner->getRelationship( user ) != ALLIES )
			return o;
		if ( fallback == nullptr )
			fallback = o;
	}
	return fallback;
}

/// (81F430, E1) the node the miner was loaded at last (+52), as long as it is there at all; else the search
static Object *ra3LocateNode( Object *miner )
{
	const AIUpdateInterface *ai = miner->getAI();
	const SageMachine *root = ai ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
	Object *node = root != nullptr ? TheGameLogic->findObjectByID( root->getRA3OreNode() ) : nullptr;
	return node != nullptr ? node : ra3SearchNode( miner );
}

/// (827680, enter and update, E1) one that is nowhere yet (its x and z 0) waits; a node: the goal, success; none: failure (-> 2002)
class RA3LocateNodeState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LocateNodeState, "RA3LocateNodeState" )
public:
	RA3LocateNodeState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return locate(); }
	virtual StateReturnType update() override { return locate(); }
	virtual void onExit( StateExitType status ) override { }
private:
	StateReturnType locate()
	{
		Object *obj = getMachineOwner();
		if ( obj->getPosition()->x == 0.0f && obj->getPosition()->z == 0.0f )
			return STATE_CONTINUE;
		if ( RA3QueueDockBehavior::isOld() )
			return locateOld();
		Object *node = ra3LocateNode( obj );
		if ( node == nullptr )
			return STATE_FAILURE;
		getMachine()->setGoalObject( node );
		return STATE_SUCCESS;
	}
	StateReturnType locateOld();
};
RA3LocateNodeState::~RA3LocateNodeState() { }

/// (F11) 2001 UnitAILocateRefineryState (enter 7EDD60, fminer.c 695-741, E1; update 8805C0: go on): the nearest object
/// within 100000 of the miner's player (Obj_fieldPointer418X) with KindOf 131 (a refinery), not the miner (a partition
/// query, Query_mid0): the goal, the goal point its position (the angle FLT_MAX), success; none: failure (-> 2003).
/// With CSE_RA3_LOCATE_REFINERY_OLD=1: ResourceGatheringManager::findBestSupplyCenter (the supply truck's: its preferred dock first,
/// else the nearest of the player's supply centres)
static Bool switchedOff( const char *old )
{
	return !RA3Pathfinder::ra3Rules4Game() || ( old != nullptr && old[0] == '1' );
}

/// a player's living refineries
class PartitionFilterRA3Refinery : public PartitionFilter
{
public:
	explicit PartitionFilterRA3Refinery( const Player *owner ) : m_owner( owner ) { }
	virtual Bool allow( Object *obj ) override
	{
		return obj->getControllingPlayer() == m_owner && !obj->isEffectivelyDead()
			&& RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "REFINERY" );
	}
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "PartitionFilterRA3Refinery"; }
#endif
private:
	const Player *const m_owner;
};

/// CSE_RA3_LOCATE_REFINERY_OLD=1: the resource manager's choice, a dock the player sent it to first
class RA3LocateRefineryState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LocateRefineryState, "RA3LocateRefineryState" )
public:
	RA3LocateRefineryState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		Player *player = obj->getControllingPlayer();
		ResourceGatheringManager *manager = player ? player->getResourceGatheringManager() : nullptr;
		Object *refinery = nullptr;
		if ( RA3QueueDockBehavior::isOld() && switchedOff( CSE_LOGIC_ENV("CSE_RA3_LOCATE_REFINERY_OLD") ) )
			refinery = manager ? manager->findBestSupplyCenter( obj ) : nullptr;
		else
		{
			PartitionFilterRA3Refinery own( player );
			PartitionFilter *filters[] = { &own, nullptr };
			refinery = ThePartitionManager->getClosestObject( obj, 100000.0f, FROM_CENTER_2D, filters );
		}
		if ( refinery == nullptr )
			return STATE_FAILURE;
		getMachine()->setGoalObject( refinery );
		getMachine()->setGoalPosition( refinery->getPosition() );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
};
RA3LocateRefineryState::~RA3LocateRefineryState() { }

/// 105 UnitAIDockWithNodeState / 14 UnitAIDeliverOreState (enter 7F3D80, update 7F49B0, E1: the child 801070 / 800A80 with this
/// machine's goal; leaving 7F3DC0 / 7F3A70, E1: it ignores nothing on its way any more, it has no place at the goal's dock any more, 105
/// called away (exit type 1): the node has no recent user, the child goes)
class RA3OreDockState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3OreDockState, "RA3OreDockState" )
public:
	RA3OreDockState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return enterChild(); }
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override
	{
		if ( RA3QueueDockBehavior::isOld() )
		{
			onExitOld( status );
			return;
		}
		Object *obj = getMachineOwner();
		Object *goal = getMachineGoalObject();
		if ( AIUpdateInterface *ai = obj->getAI() )
			ai->ignoreObstacle( nullptr );
		if ( RA3QueueDockBehavior *dock = RA3QueueDockBehavior::of( goal ) )
		{
			dock->take( RA3QueueDockBehavior::PLACE_NONE, obj->getID() );
			RA3OreNodeBehavior *node = getDef().id == 105 && status == EXIT_RESET ? RA3OreNodeBehavior::of( goal ) : nullptr;
			if ( node != nullptr )
				node->ra3NoteRecentUser( INVALID_ID );
		}
		releaseChild();
	}
private:
	void onExitOld( StateExitType status );
};
RA3OreDockState::~RA3OreDockState() { }

/// UnitAIDockCanGoDirect (801070's 2001, 800A80's 2002; enter 81F0F0, E1; update 8805C0): straight to the dock, past the line? Not when
/// another has one of its three bones (6D50A0; nothing is taken here: two may both go, the original's), when the way there is blocked, or by
/// where the miner stands (dockPlacementFails). No goal: yes (the next state fails)
class RA3DockCanGoDirectState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DockCanGoDirectState, "RA3DockCanGoDirectState" )
public:
	RA3DockCanGoDirectState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( RA3QueueDockBehavior::isOld() )
			return onEnterOld();
		const RA3QueueDockBehavior *dock = goalQueueDock( this );
		if ( dock == nullptr )
			return STATE_SUCCESS;
		if ( dock->isInUseByOther( getMachineOwner()->getID() ) || goalBlocked( this, 0 ) )
			return STATE_FAILURE;
		if ( dockPlacementFails( getMachineOwner(), getMachineGoalObject(), nullptr ) )
		{
			PerfStats::count( PerfStats::CNT_DOCK_PLACE_FAIL );	// -perfReport (reads only)
			return STATE_FAILURE;
		}
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
private:
	StateReturnType onEnterOld();
};
RA3DockCanGoDirectState::~RA3DockCanGoDirectState() { }

/// UnitAIGetBestBoneState (801070's 2010, 800A80's 2003; enter 8805C0: go on; update 7F3E40, E1): the best place at the dock for the miner
/// (6D4EF0). The entry or another bone: success (-> SetDestinationBone 0); in the line: the goal point there, to be adjusted (+124),
/// failure (-> the move there). No goal or no dock: failure. Leaving, 7EDCA0: RESET_GOAL_POSITION on, so that the next move's end
/// keeps the path (7F6D30)
class RA3GetBestBoneState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GetBestBoneState, "RA3GetBestBoneState" )
public:
	RA3GetBestBoneState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return STATE_CONTINUE; }
	virtual StateReturnType update() override
	{
		if ( RA3QueueDockBehavior::isOld() )
			return updateOld();
		RA3QueueDockBehavior *dock = goalQueueDock( this );
		if ( dock == nullptr )
			return STATE_FAILURE;
		SageChildMachine *machine = childOf( this );
		const UnsignedInt best = dock->bestPlace( getMachineOwner()->getID() );
		machine->setCursor( (Int)best );
		if ( best < BONE_LINE )
			return STATE_SUCCESS;
		Coord3D pos;
		dock->getPlace( best, pos );
		machine->setGoalPoint( &pos, FLT_MAX );
		setAdjust( machine, TRUE );
		return STATE_FAILURE;
	}
	virtual void onExit( StateExitType status ) override
	{
		RA3WeaponStatuses::set( getMachineOwner(), "RESET_GOAL_POSITION", TRUE );
	}
private:
	StateReturnType updateOld();
};
RA3GetBestBoneState::~RA3GetBestBoneState() { }

/// (F11) UnitAIMoveToGoalState in 801070 / 800A80 (the callbacks of root 1: 7F6D00 / 7F49B0 / 7F6D30 with 803CB0;
/// conditions 7F2460 -> GetBestBone and 7FDF80 -> 9999 on the line's and the enter bone's moves): as 1
/// (RA3UnitMoveToGoalState) to the machine's point, the bone's: 803CB0 gets the point and no goal
/// object (609A70, E1). The rest is the old switches' alone (CSE_RA3_DOCK_IGNORE_OLD, the wait of 3 frames before a path): to a bone (not the line) of a dock that lets
/// dockers through (isAllowPassthroughType), the dock is no obstacle to the path (ignoreObstacle, as AIDockMachine's
/// moves; the pathfinder's checkDestination honours it); to a turntable's dock bone the path at once (as
/// AIDockMoveToDockState, R6.1: friend_ra3ForgetPathTime). (e14_s56: S5) The ignore is SetDestinationBone's (7F3F00):
/// this move sets none (with CSE_RA3_DOCK_IGNORE_OLD=1 it does as before: a bone, not the line, of a passthrough dock)
class RA3DockMoveToGoalState : public RA3UnitMoveToGoalState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DockMoveToGoalState, "RA3DockMoveToGoalState" )
public:
	RA3DockMoveToGoalState( StateMachine *machine, const SageFsm::StateDef &def ) : RA3UnitMoveToGoalState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *goal = getMachineGoalObject();
		DockUpdateInterface *dock = goal ? goal->getDockUpdateInterface() : nullptr;	// (CSE_RA3_QUEUE_DOCK_OLD=1; else none)
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		const Int bone = childOf( this )->getCursor();
		if ( dockIgnoreOld() && ai && dock && bone < BONE_LINE && dock->isAllowPassthroughType() )
			ai->ignoreObstacle( goal );
		AsciiString table;
		Real angle = 0.0f;
		const RA3QueueDockBehavior *qDock = goal ? RA3QueueDockBehavior::of( goal ) : nullptr;
		if ( ai && qDock && bone == BONE_DOCK && qDock->getTurnTable( table, 0.0f, angle ) )
			ai->friend_forgetPathTime();
		return RA3UnitMoveToGoalState::onEnter();
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		RA3UnitMoveToGoalState::prepareChild( child );
		child->setGoalObject( nullptr );
		child->setGoalPosition( getMachineGoalPosition() );
		// (the dock package W2) the dock machine's +124 for the move (6114D0 / 7F6940 read the move's)
		if ( !dockSnapOld() )
			setAdjust( child, !noAdjust( this ) );
	}
};
RA3DockMoveToGoalState::~RA3DockMoveToGoalState() { }

/// UnitAIUpdateNodeState (enter 7EDE70, E1; update 8805C0): the miner has got to its place and takes it (6D4DE0), whoever had it. No goal:
/// failure
class RA3UpdateNodeState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UpdateNodeState, "RA3UpdateNodeState" )
public:
	RA3UpdateNodeState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( RA3QueueDockBehavior::isOld() )
			return onEnterOld();
		RA3QueueDockBehavior *dock = goalQueueDock( this );
		if ( dock == nullptr )
			return STATE_FAILURE;
		dock->take( (UnsignedInt)childOf( this )->getCursor(), getMachineOwner()->getID() );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { }
private:
	StateReturnType onEnterOld();
};
RA3UpdateNodeState::~RA3UpdateNodeState() { }

/// UnitAISetDestinationBoneState (enter and update 801460 -> 7F3F00, E1; its bone, param, is its constructor's: 0 / 1 / 2): that bone is
/// the miner's place to be and the goal point. The entry: the point adjusted (+124), the way there ignoring nothing; else as it is, the
/// goal ignored (73B320) - but not to the dock of one that still unpacks (its status word's 162, UNPACKING): it waits. No goal: failure
/// (the miner module's +32 is the goal's id: the computer counts the harvesters of a mine by it, 8955F0)
class RA3SetDestinationBoneState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SetDestinationBoneState, "RA3SetDestinationBoneState" )
public:
	RA3SetDestinationBoneState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return setBone(); }
	virtual StateReturnType update() override { return setBone(); }
	virtual void onExit( StateExitType status ) override { }
private:
	StateReturnType setBone()
	{
		if ( RA3QueueDockBehavior::isOld() )
			return setBoneOld();
		RA3QueueDockBehavior *dock = goalQueueDock( this );
		if ( dock == nullptr )
			return STATE_FAILURE;
		Object *goal = getMachineGoalObject();
		SageChildMachine *machine = childOf( this );
		const Int bone = getDef().param;
		machine->setCursor( bone );
		if ( RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of( getMachineOwner() ) )
			miner->setLastDock( goal->getID() );
		Coord3D pos;
		dock->getPlace( (UnsignedInt)bone, pos );
		machine->setGoalPoint( &pos, FLT_MAX );
		setAdjust( machine, bone == BONE_ENTER );
		if ( bone == BONE_DOCK && RA3WeaponStatuses::isOn( goal, "UNPACKING" ) )
			return STATE_CONTINUE;
		if ( AIUpdateInterface *ai = getMachineOwner()->getAI() )
			ai->ignoreObstacle( bone == BONE_ENTER ? nullptr : goal );
		return STATE_SUCCESS;
	}
	StateReturnType setBoneOld();
};
RA3SetDestinationBoneState::~RA3SetDestinationBoneState() { }

/// 801070's 2009 UnitAIWaitForDeliveryState (param 0; enter 7EDEC0, update 7EDF30, leaving 7EDF60, E1) and 800A80's 2001
/// UnitAIDeliverToRefineryState (param 1; enter 800EC0, update 7F3AD0, leaving 800FD0, E1 + E2; condition 7FDFD0 -> 2014)
class RA3DockActionState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DockActionState, "RA3DockActionState" )
public:
	RA3DockActionState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_next( 0 ) { }
	virtual StateReturnType onEnter() override
	{
		if ( RA3QueueDockBehavior::isOld() )
			return onEnterOld();
		return getDef().param == 1 ? startUnloading() : startLoading();
	}
	virtual StateReturnType update() override
	{
		if ( RA3QueueDockBehavior::isOld() )
			return updateOld();
		return getDef().param == 1 ? unload() : waitForLoad();
	}
	virtual void onExit( StateExitType status ) override
	{
		if ( RA3QueueDockBehavior::isOld() )
			onExitOld();
		else if ( getDef().param == 1 )
		{
			// (800FD0; what it tells, 86A8D0, of a player whose income is more than its worth is for the screen: the one who listens is AD3370's)
			getMachineOwner()->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
			RA3WeaponStatuses::set( getMachineOwner(), "IMMOBILE_ALLOW_ROTATE", FALSE );
		}
		else
		{
			if ( RA3OreNodeBehavior *node = RA3OreNodeBehavior::of( getMachineGoalObject() ) )
				node->ra3MinerLeaves( getMachineOwner()->getID() );
			if ( RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of( getMachineOwner() ) )
				miner->showLoad();
		}
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 2;	// (rules 4, E234 12-12, P1 REFINE_STEP) 2: m_ra3Step
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferUnsignedInt( &m_next );
		if ( version >= 2 )
			xfer->xferBool( &m_ra3Step );
	}
	virtual void loadPostProcess() override { }
private:
	/// (7EDEC0) only one that stands at the dock and has it: the mine's crane told of it, the node remembered, a new load
	StateReturnType startLoading()
	{
		Object *obj = getMachineOwner();
		RA3QueueDockBehavior *dock = goalQueueDock( this );
		RA3OreNodeBehavior *node = RA3OreNodeBehavior::of( getMachineGoalObject() );
		RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of( obj );
		if ( dock == nullptr || node == nullptr || miner == nullptr || !dock->serves( obj ) )
			return STATE_FAILURE;
		node->ra3MinerWaits( obj->getID() );
		if ( SageMachine *root = dynamic_cast<SageMachine *>( obj->getAI()->getRootStateMachine() ) )
			root->setRA3OreNode( getMachineGoalObject()->getID() );
		miner->beginLoad( 1.0f );	// (the node's units have its CashMultiplier in them)
		return STATE_CONTINUE;
	}
	/// (7EDF30) until the mine says it is done (81F620)
	StateReturnType waitForLoad()
	{
		const RA3OreNodeBehavior *node = RA3OreNodeBehavior::of( getMachineGoalObject() );
		if ( node != nullptr && node->ra3MinerLoaded( getMachineOwner()->getID() ) )
			return STATE_SUCCESS;
		if ( RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of( getMachineOwner() ) )
			miner->showLoad();
		return STATE_CONTINUE;
	}
	/// (800EC0: whole seconds of its DeliveryTime, in frames)
	UnsignedInt unloadFrames() const
	{
		const RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of( getMachineOwner() );
		return miner != nullptr ? RA3OreNodeBehavior::ra3WholeSecondsFrames( miner->getDeliveryTime() ) : 0;
	}
	/// (800EC0) only one that stands at the dock and has it: the refinery's look, the miner on the turntable, its look, status 52
	StateReturnType startUnloading()
	{
		Object *obj = getMachineOwner();
		const UnsignedInt frames = unloadFrames();
		m_next = TheGameLogic->getFrame() + frames;
		RA3QueueDockBehavior *dock = goalQueueDock( this );
		if ( dock == nullptr || !dock->serves( obj ) )
			return STATE_FAILURE;
		dock->showDocking( frames );
		dock->putOnTable( obj );
		obj->setModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
		RA3WeaponStatuses::set( obj, "IMMOBILE_ALLOW_ROTATE", TRUE );
		return STATE_CONTINUE;
	}
	/// (7F3AD0) DeliveryCapacity / frames units a frame, the table turned with it; what is left at the end, half a turn made. A frame
	/// longer for each in which its player has no room for so much money or the refinery is disabled: nothing then
	StateReturnType unload()
	{
		Object *obj = getMachineOwner();
		RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of( obj );
		Player *player = obj->getControllingPlayer();
		if ( miner == nullptr )
			return STATE_FAILURE;
		const UnsignedInt frames = unloadFrames();
		UnsignedInt units = (UnsignedInt)miner->getDeliveryCapacity();
		if ( frames > 0 )
			units /= frames;
		if ( player != nullptr && RA3Player::of( player )->underMoneyCap( units ) < units )
		{
			++m_next;
			return STATE_CONTINUE;
		}
		const Object *refinery = getMachineGoalObject();
		RA3QueueDockBehavior *dock = goalQueueDock( this );
		if ( refinery != nullptr && refinery->isDisabled() )
		{
			++m_next;
			return STATE_CONTINUE;
		}
		if ( dock != nullptr )
			dock->turnTable( obj, frames, m_next );
		if ( player != nullptr )
			pay( player, miner->unload( units ) );
		if ( TheGameLogic->getFrame() < m_next )
		{
			miner->showLoad();
			return STATE_CONTINUE;
		}
		if ( player != nullptr )
			pay( player, miner->unload( (UnsignedInt)miner->getLoad() ) );
		miner->clearLoad();
		miner->showLoad();
		if ( dock != nullptr )
			dock->flipTable();
		return STATE_SUCCESS;
	}
	/// (84CA30 -> 8493A0 with category 2) to the miner's player, whole money only, the rest kept
	void pay( Player *player, Real worth )
	{
		const UnsignedInt paid = RA3Player::of( player )->earn( (UnsignedInt)worth, 2 );
		if ( paid > 0 )
			player->getScoreKeeper()->addMoneyEarned( paid );
		if ( RA3QueueDockBehavior::ra3RefineLog() )
			fprintf( stderr, "[ra3refine] f%u miner %u: paid %u for %.0f, money %u\n", TheGameLogic->getFrame(), (unsigned)getMachineOwner()->getID(),
				paid, worth, player->getMoney()->countMoney() );
	}

	// CSE_RA3_QUEUE_DOCK_OLD=1 (RA3FsmTableDockOld.inl)
	static Bool minerDockOreDrawOn();
	StateReturnType onEnterOld();
	StateReturnType updateOld();
	void onExitOld();
	UnsignedInt delay();
	RA3QueueDockBehavior *ra3RefineryDock();
	RA3OreMinerBehavior *minerBehavior();
	UnsignedInt stepFrames();
	Bool refineStepStart();
	Bool refineStep();
	Bool m_ra3Step = FALSE;	///< (E234) this unload pays frame by frame (the old switch's; saved, version 2)
	UnsignedInt m_next;			///< (+32) the unload's end
};
RA3DockActionState::~RA3DockActionState() { }

/// the ore mine's own machine, 810440 OreNodeStateMachine (mode 8; RA3FsmTable.inl's rows): param 0 2002 UnitAIWaitForMinerState
/// (7EDFC0), 1 2003 UnitAIDeliverState (81F4C0, 81F620), 2 2004 UnitAIMoveToExtractState, 3 2000 UnitAIExtractState, 4 2001
/// UnitAIMoveToDeliverState (the three timed: 7EF3C0, one less each update, success at 0). Its times: whole seconds in frames. 2003 with
/// no miner any more goes on to its end as well. The mine's part is RA3OreNodeBehavior's, the turntable is turned here: in 2003 the miner
/// at the dock's place 1 with it, whoever it is by then, but not a disabled one; half a turn is made at the end with nobody on it too
class RA3OreNodeState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3OreNodeState, "RA3OreNodeState" )
public:
	RA3OreNodeState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( RA3OreNodeBehavior *oreNode = nodeOreBehavior() )
		{
			oreNode->ra3SetNodeDriven();
			switch ( getDef().param )
			{
				case 0: oreNode->ra3NodePhase( 0, 0 ); break;
				case 1:
					oreNode->ra3NodeStartDelivery();
					startTable();
					break;
				case 2: oreNode->ra3NodePhase( 2, RA3OreNodeBehavior::ra3WholeSecondsFrames( oreNode->ra3MoveToExtractTime() ) ); break;
				case 3: oreNode->ra3NodePhase( 3, RA3OreNodeBehavior::ra3WholeSecondsFrames( oreNode->ra3ExtractTime() ) ); break;
				default: oreNode->ra3NodePhase( 4, RA3OreNodeBehavior::ra3WholeSecondsFrames( oreNode->ra3MoveToDeliverTime() ) ); break;
			}
		}
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override
	{
		if ( RA3OreNodeBehavior *oreNode = nodeOreBehavior() )
		{
			oreNode->ra3SetNodeDriven();
			if ( getDef().param == 0 )
				return oreNode->ra3NodeMinerWaiting() ? STATE_SUCCESS : STATE_CONTINUE;
			if ( getDef().param == 1 )
				turnTable();
			if ( !oreNode->ra3NodePhaseDone() )
			{
				if ( getDef().param == 1 )
					oreNode->ra3NodeDeliverStep();
				return STATE_CONTINUE;
			}
			if ( getDef().param == 1 )
				oreNode->ra3NodeDeliver();
			return STATE_SUCCESS;
		}
		return STATE_CONTINUE;
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 2;	// 2: m_tableEnd
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		if ( version >= 2 )
			xfer->xferUnsignedInt( &m_tableEnd );
	}
	virtual void loadPostProcess() override { }
private:
	UnsignedInt tableFrames() const
	{
		return RA3OreNodeBehavior::ra3WholeSecondsFrames( RA3OreNodeBehavior::dataOf( getMachineOwner()->getTemplate() )->m_deliveryTime );
	}
	static Object *minerAt( const RA3QueueDockBehavior *dock )
	{
		return TheGameLogic->findObjectByID( dock->userOf( RA3QueueDockBehavior::PLACE_DOCK ) );
	}
	/// (81F4C0)
	void startTable()
	{
		m_tableEnd = TheGameLogic->getFrame() + tableFrames();
		RA3QueueDockBehavior *dock = RA3QueueDockBehavior::of( getMachineOwner() );
		if ( dock != nullptr && !RA3QueueDockBehavior::isOld() )
			dock->putOnTable( minerAt( dock ) );
	}
	/// (81F620)
	void turnTable()
	{
		RA3QueueDockBehavior *dock = RA3QueueDockBehavior::of( getMachineOwner() );
		if ( dock == nullptr || RA3QueueDockBehavior::isOld() )
			return;
		Object *miner = minerAt( dock );
		if ( miner != nullptr && !miner->isDisabled() )
			dock->turnTable( miner, tableFrames(), m_tableEnd );
		if ( TheGameLogic->getFrame() >= m_tableEnd )
			dock->flipTable();
	}
	UnsignedInt m_tableEnd = 0;
	RA3OreNodeBehavior *nodeOreBehavior()
	{
		RA3OreNodeBehavior *node = RA3OreNodeBehavior::of( getMachineOwner() );
		return node && node->hasRA3Crane() ? node : nullptr;
	}
};
RA3OreNodeState::~RA3OreNodeState() { }
State *makeOreNode( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3OreNodeState)( machine, def ); }

/// 800A80's 2014 UnitAIKillMinerState (enter 7EDCF0, E1; update 7EF2A0): the refinery is dead under the miner: the same kills it (its
/// body's last damage: the source, the type, the death). Success
class RA3KillMinerState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3KillMinerState, "RA3KillMinerState" )
public:
	RA3KillMinerState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		const Object *refinery = getMachineGoalObject();
		const BodyModuleInterface *body = refinery != nullptr ? refinery->getBodyModule() : nullptr;
		const DamageInfo *last = body != nullptr ? body->getLastDamageInfo() : nullptr;
		if ( last != nullptr )
		{
			Object *miner = getMachineOwner();
			DamageInfo damage;
			damage.in.m_damageType = last->in.m_damageType;
			damage.in.m_deathType = last->in.m_deathType;
			damage.in.m_sourceID = last->in.m_sourceID;
			damage.in.m_amount = miner->getBodyModule()->getMaxHealth();	// (79EA50)
			damage.in.m_kill = TRUE;
			miner->attemptDamage( &damage );
		}
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
};
RA3KillMinerState::~RA3KillMinerState() { }

#include "RA3FsmTableDockOld.inl"

State *makeLocateNode( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3LocateNodeState)( machine, def ); }
State *makeLocateRefinery( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3LocateRefineryState)( machine, def ); }
State *makeOreDock( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3OreDockState)( machine, def ); }
State *makeDockCanGoDirect( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3DockCanGoDirectState)( machine, def ); }
State *makeGetBestBone( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3GetBestBoneState)( machine, def ); }
State *makeDockMoveToGoal( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3DockMoveToGoalState)( machine, def ); }
State *makeUpdateNode( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UpdateNodeState)( machine, def ); }
State *makeSetDestinationBone( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3SetDestinationBoneState)( machine, def ); }
State *makeDockAction( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3DockActionState)( machine, def ); }
State *makeKillMiner( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3KillMinerState)( machine, def ); }

/// 801070's moves to the line and to the enter bone (2011, 2002: C5756C): 7F2460 -> 2010, 7FDF80 -> 9999
const SageFsm::CondDef NODE_LINE_CONDS[] =
{
	{ &bestBoneChanged, 2010, 0, "best bone changed" },
	{ &goalBlocked, (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "goal blocked" },
};
/// 800A80's (2004, 2007: C574D8): 7F2460 -> 2003, 7FDF80 -> 9999
const SageFsm::CondDef REFINERY_LINE_CONDS[] =
{
	{ &bestBoneChanged, 2003, 0, "best bone changed" },
	{ &goalBlocked, (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "goal blocked" },
};
/// 800A80's 2001 (C574B8): 7FDFD0 -> 2014
const SageFsm::CondDef DELIVER_CONDS[] = { { &refineryTakesMiner, 2014, 0, "refinery takes the miner" } };

/// 801070 DockWithNodeStateMachine (state_defs_r20.tsv, the original's order: 2001 the default; the bones of 2000 / 2004
/// / 2007 their constructor's 0 / 1 / 2, in param)
const SageFsm::StateDef DOCK_WITH_NODE_ROWS[] =
{
	{ 2001, "UnitAIDockCanGoDirect",         &makeDockCanGoDirect,    0, 2004, 2010, nullptr, 0, nullptr, 0 },
	{ 2010, "UnitAIGetBestBoneState",        &makeGetBestBone,        0, 2000, 2011, nullptr, 0, nullptr, 0 },
	{ 2011, "UnitAIMoveToGoalState",         &makeDockMoveToGoal,     0, 2012, EXIT_MACHINE_WITH_FAILURE, NODE_LINE_CONDS, 2, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 2012, "UnitAIUpdateNodeState",         &makeUpdateNode,         0, 2010, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2000, "UnitAISetDestinationBoneState", &makeSetDestinationBone, BONE_ENTER, 2002, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2002, "UnitAIMoveToGoalState",         &makeDockMoveToGoal,     0, 2003, EXIT_MACHINE_WITH_FAILURE, NODE_LINE_CONDS, 2, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 2003, "UnitAIUpdateNodeState",         &makeUpdateNode,         0, 2004, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2004, "UnitAISetDestinationBoneState", &makeSetDestinationBone, BONE_DOCK, 2005, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2005, "UnitAIMoveToGoalState",         &makeDockMoveToGoal,     0, 2006, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 2006, "UnitAIUpdateNodeState",         &makeUpdateNode,         0, 2009, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2009, "UnitAIWaitForDeliveryState",    &makeDockAction,         0, 2007, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2007, "UnitAISetDestinationBoneState", &makeSetDestinationBone, BONE_EXIT, 2008, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2008, "UnitAIMoveToGoalState",         &makeDockMoveToGoal,     0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::MachineDef DOCK_WITH_NODE_MACHINE =
{
	"DockWithNodeStateMachine", 0x801070, DOCK_WITH_NODE_ROWS, (UnsignedShort)( sizeof(DOCK_WITH_NODE_ROWS) / sizeof(DOCK_WITH_NODE_ROWS[0]) )
};

/// 800A80 DeliverOreStateMachine (state_defs_r20.tsv, the original's order: 2002 the default; the bones of 2006 / 2009
/// / 2012 their constructor's 0 / 1 / 2)
const SageFsm::StateDef DELIVER_ORE_ROWS[] =
{
	{ 2002, "UnitAIDockCanGoDirect",         &makeDockCanGoDirect,    0, 2009, 2003, nullptr, 0, nullptr, 0 },
	{ 2003, "UnitAIGetBestBoneState",        &makeGetBestBone,        0, 2006, 2004, nullptr, 0, nullptr, 0 },
	{ 2004, "UnitAIMoveToGoalState",         &makeDockMoveToGoal,     0, 2005, EXIT_MACHINE_WITH_FAILURE, REFINERY_LINE_CONDS, 2, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 2005, "UnitAIUpdateNodeState",         &makeUpdateNode,         0, 2003, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2006, "UnitAISetDestinationBoneState", &makeSetDestinationBone, BONE_ENTER, 2007, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2007, "UnitAIMoveToGoalState",         &makeDockMoveToGoal,     0, 2008, EXIT_MACHINE_WITH_FAILURE, REFINERY_LINE_CONDS, 2, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 2008, "UnitAIUpdateNodeState",         &makeUpdateNode,         0, 2009, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2009, "UnitAISetDestinationBoneState", &makeSetDestinationBone, BONE_DOCK, 2010, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2010, "UnitAIMoveToGoalState",         &makeDockMoveToGoal,     0, 2011, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 2011, "UnitAIUpdateNodeState",         &makeUpdateNode,         0, 2001, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2001, "UnitAIDeliverToRefineryState",  &makeDockAction,         1, 2012, EXIT_MACHINE_WITH_FAILURE, DELIVER_CONDS, 1, nullptr, 0 },
	{ 2012, "UnitAISetDestinationBoneState", &makeSetDestinationBone, BONE_EXIT, 2013, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2013, "UnitAIMoveToGoalState",         &makeDockMoveToGoal,     0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 2014, "UnitAIKillMinerState",          &makeKillMiner,          0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef DELIVER_ORE_MACHINE =
{
	"DeliverOreStateMachine", 0x800A80, DELIVER_ORE_ROWS, (UnsignedShort)( sizeof(DELIVER_ORE_ROWS) / sizeof(DELIVER_ORE_ROWS[0]) )
};

/// 80FD40's 2000 / 2001 / 14 (C5940C): 7ED9D0 -> 0
const SageFsm::CondDef MINER_CONDS[] = { { &minerBlocked, 0, 0, "miner blocked" } };
/// 80FD40's 105 (C593DC / C593EC): 7ED9D0 -> 0, 7FDF80 -> 2002
const SageFsm::CondDef DOCK_WITH_NODE_ROOT_CONDS[] =
{
	{ &minerBlocked, 0, 0, "miner blocked" },
	{ &goalBlocked, 2002, 0, "goal blocked" },
};

/// 2002 / 2003's count (7EF3B0 copies the constructor's +32): 80FD40's (int)(CDBC58 x GameLogic+0x1BC) = 15 (IDA round
/// 22 C item 1, E1: CDBC58 = float(CAF9D0) = 15.0, +0x1BC the time scale, 1.0). CSE_RA3_MINER_WAIT30_OLD=1: 30, F11's
/// guess
const Int MINER_WAIT_FRAMES = minerWait30Old() ? 30 : 15;

/// (F11) the miner loop's root rows (80FD40 / 810170, root_callbacks.tsv rows 128-133 / their 810170 copies: success,
/// failure, conditions; 2000 the default state). 2002's and 2003's failure (ebx) and 105's is 0. param: none (-1:
/// no Generals state in its place when CSE_FSM_ONLY leaves a row out; 2002 / 2003: the count; 14: AI_DOCK's)
const SageFsm::StateDef ORE_MINER_ROWS[] =
{
	{ 2000, "UnitAILocateNodeState",     &makeLocateNode,     -1, 105, 2002, MINER_CONDS, 1, nullptr, 0 },
	{ 2002, "UnitAITimedIdleState",      &makeTimedIdle,      MINER_WAIT_FRAMES, 2000, 0, nullptr, 0, nullptr, 0 },
	{ 105,  "UnitAIDockWithNodeState",   &makeOreDock,        -1, 2001, 0, DOCK_WITH_NODE_ROOT_CONDS, 2, &DOCK_WITH_NODE_MACHINE, 0 },
	{ 2001, "UnitAILocateRefineryState", &makeLocateRefinery, -1, 14, 2003, MINER_CONDS, 1, nullptr, 0 },
	{ 2003, "UnitAITimedIdleState",      &makeTimedIdle,      MINER_WAIT_FRAMES, 2001, 0, nullptr, 0, nullptr, 0 },
};
/// 14 UnitAIDeliverOreState: in MINER_ROOT's place of 14 (RA3States::DOCK: the neutral AIDockState of Generals' AI_DOCK)
const SageFsm::StateDef DELIVER_ORE_ROW =
	{ 14, "UnitAIDeliverOreState", &makeOreDock, (Int)AI_DOCK, 2000, 2003, MINER_CONDS, 1, &DELIVER_ORE_MACHINE, 0 };

//-------------------------------------------------------------------------------------------------
// (rules 4, F6) entering and leaving: mode 7's (and 3's: UNIT_ROOT) 15 UnitAIEnterGoalState (child 802190
// EnterGoalStateMachine: 1 MoveToGoal -> 2000 CanEnter), 38 UnitAIExitGoalState (child 802370 ExitGoalStateMachine: 1
// MoveToGoal) and 28 UnitAIAIMoveToAndEvacuateState (child 803590 MoveToAndEvacuateStateMachine: 1 MoveToGoal -> 108
// Evacuate). IDA round 20 C 20.7 (claude_docs/r20_results_C.md: F6 76 / 76 callbacks E1; the pseudo-code
// ida_exports_round20/.../20261105T041536Z_b1234/fsurvey.c, the rows state_defs_r20.tsv and root_callbacks.tsv, E1).
// Who is let in on touching, the doors and the letting out stay our contain modules' (Generals' OpenContain family and
// the R-steps'); the states drive them as Generals' AIEnterState / AIExitState / AIMoveAndEvacuateState did (what is
// not the original's: at each class). 54 MoveToGoalAndEnter (803EC0; IDA round 22 C item 2, E1: the player's enter order is AI command 61
// (from the group move 833E80, and five script actions) -> AI vt+0x84 (796E70) setState(54), not 15) is S-C1's (below
// ENTER_EXIT_ROWS; CSE_RA3_ENTER54_OLD=1: the enter to 15, as before). Not here, as nothing in our engine reaches them:
// mode 0's 32
// BackAwayAndCower (809090, its enter 818270: mode 0's rows have no 32 and nothing starts it), mode 3's own 54 / 38
// (802D90 / 7F6550: mode 3 takes mode 7's rows). CSE_RA3_ENTER_OLD=1, CSE_RA3_EXIT_OLD=1, CSE_RA3_MOVE_EVACUATE_OLD=1:
// that root neutral (Generals' state), as before
//-------------------------------------------------------------------------------------------------

/// (F6) CSE_RA3_ENTER_OLD=1: 15 neutral (Generals' AIEnterState), as before
Bool enterOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ENTER_OLD") && CSE_LOGIC_ENV("CSE_RA3_ENTER_OLD")[0] == '1';
	return old;
}
/// (F6) CSE_RA3_EXIT_OLD=1: 38 neutral (Generals' AIExitState), as before
Bool exitOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_EXIT_OLD") && CSE_LOGIC_ENV("CSE_RA3_EXIT_OLD")[0] == '1';
	return old;
}
/// (F6) CSE_RA3_MOVE_EVACUATE_OLD=1: 28 neutral (Generals' AIMoveAndEvacuateState with the round 18 rule), as before
Bool moveEvacuateOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_MOVE_EVACUATE_OLD") && CSE_LOGIC_ENV("CSE_RA3_MOVE_EVACUATE_OLD")[0] == '1';
	return old;
}

/// (744EE0, E1) what it is in: the outermost. CSE_RA3_INSIDE_OUTER_OLD=1: the one that holds it
static const Object *insideOf( const Object *obj )
{
	return stateOf112( CSE_LOGIC_ENV("CSE_RA3_INSIDE_OUTER_OLD") ) ? outermostOf( obj ) : obj->getContainedBy();
}
/// (F6) 7F2430 (fsurvey.c, E1): the machine's owner and goal there and the owner's container (744EE0) is the goal: true
/// (root 15: -> 77 GarrisonedState; 803EC0's 15: -> 9998). Ours: root 15 -> 77 (F9, buildGarrisonRows; with
/// CSE_RA3_GARRISON_OLD=1 -> 0, as Generals' AI_ENTER, to the idle state)
Bool insideGoal( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	const Object *goal = state->getMachineGoalObject();
	return obj && goal && insideOf( obj ) == goal;
}

/// (F6) 7FDDF0 (fsurvey.c, E1; 802190's 1 and 2000 -> 9999): no goal: true; else the owner's own check of entering it
/// (Gate_or0 with the AI's command source, its virtual +648) and the goal's slot for it (6FDB00, its +36 virtual +72):
/// false when they let it, else true. Ours: no goal: true; inside it already: false; else Generals' check,
/// TheActionManager::canEnterObject (the AI's last command source, CHECK_CAPACITY), failing: true
Bool cannotEnter( State *state, Int arg )
{
	Object *obj = state->getMachineOwner();
	Object *goal = state->getMachineGoalObject();
	if ( goal == nullptr )
		return true;
	if ( insideOf( obj ) == goal )
		return false;
	const AIUpdateInterface *ai = obj->getAI();
	return ai == nullptr || !TheActionManager->canEnterObject( obj, goal, ai->getLastCommandSource(), CHECK_CAPACITY );
}

/// (6FDB80, 985EC0, 988110; E1) where who enters it walks to: a STRUCTURE's middle, that of the box round its shapes (one shape: that one's; one less
/// than 1 in all its measures does not count; with one that is no box: its place), turned with it, as high as its place; anything else's place.
/// CSE_RA3_ENTRY_POINT_OLD=1: always its place, as before
static Coord3D entryPointOf( const Object *goal )
{
	Coord3D at = *goal->getPosition();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf( goal->getGeometryInfo() );
	if ( shapes == nullptr || shapes->empty() || !goal->isKindOf( KINDOF_STRUCTURE ) ||
		!RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_ENTRY_POINT_OLD") ) )
		return at;
	Real x = 0.0f, y = 0.0f;
	if ( shapes->size() == 1 )
	{
		x = shapes->front().x;
		y = shapes->front().y;
	}
	else
	{
		Real loX = FLT_MAX, loY = FLT_MAX, hiX = -FLT_MAX, hiY = -FLT_MAX;
		for ( const RA3GeometryShape &s : *shapes )
		{
			if ( s.majorRadius < 1.0f && s.minorRadius < 1.0f && s.height < 1.0f )
				continue;
			if ( s.type != GEOMETRY_BOX )
				return at;
			loX = std::min<Real>( loX, s.x - s.majorRadius );
			loY = std::min<Real>( loY, s.y - s.minorRadius );
			hiX = std::max<Real>( hiX, s.x + s.majorRadius );
			hiY = std::max<Real>( hiY, s.y + s.minorRadius );
		}
		if ( hiX < loX )
			return at;
		x = ( loX + hiX ) * 0.5f;
		y = ( loY + hiY ) * 0.5f;
	}
	const Real c = Cos( goal->getOrientation() ), s = Sin( goal->getOrientation() );
	at.x += x * c - y * s;
	at.y += x * s + y * c;
	return at;
}

/// (S-C1) 803EC0, below (54's child; 15 inside it leaves 54's link to 54)
extern const SageFsm::MachineDef ENTER54_MACHINE;
extern const SageFsm::MachineDef ENTER54_WAIT_MACHINE;

/// CustomSageEngine (rules 4, E216 12-08 (phase B 12-09), 9-3 SLAUGHTER) whether obj stands within its
/// bounding radius + 2 cells, at least 3 cells, of goal's footprint on the ground plane (a box: in the goal's frame, MajorRadius along
/// its x, MinorRadius along its y; else its MajorRadius circle): where a vehicle's move to a building ends (the calibrations e216hc2 /
/// e216hc4: a Hammer tank 25.7 / 31, a Sickle 30.5, a Terror Drone 26 / 27.7 from the crane's box (its radius 5: + 2 cells left it
/// out, hence at least 3 cells); only a straight run into it collided). Asked where 15's child fails (its move ended short:
/// RA3EnterGoalState::update) and in 2000 (RA3CanEnterState)
/// (E249 12-13, the third cycle's group 2 no. 20 L9: R50-09 = r50_result_B R50B-15, 751460, E2; t50a c = r50_t50a_result_C R50TC-4,
/// E3: the original's vehicle goes in by collision, 6FD190 -> 751460 -> 750090 -> 7D37F0 in one frame, its AI's enter goal the crane)
/// that way is ours too: RA3OpenContain::onCollide. This is asked with CSE_RA3_SLAUGHTER_NEAR_OLD=1 only
/// (E260 12-14, the 51st round's: R51-63 = R51TA-20, t51a c-c, E3: 1413 taken at 64.5 from the crane's centre, the two bounding circles'
/// sum 65.7 (42.4 + 23.3), not at 69.7 a frame before: the original's touch is the centres within the bounding radii; ours still the
/// footprint's + 2 cells. 6FBE70, E1: their shapes, each two frames on, meet: RA3ContactManager)
static Bool ra3NearFootprint( const Object *obj, const Object *goal )
{
	if ( RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_SLAUGHTER_NEAR_OLD") ) )
		return FALSE;		// (751460: they touch, or it does not go in)
	const GeometryInfo &g = goal->getGeometryInfo();
	const Real dx = obj->getPosition()->x - goal->getPosition()->x;
	const Real dy = obj->getPosition()->y - goal->getPosition()->y;
	Real d;
	if ( g.getGeomType() == GEOMETRY_BOX )
	{
		const Real a = goal->getOrientation();
		const Real c = cosf( a ), s = sinf( a );
		const Real lx = fabsf( dx * c + dy * s ) - g.getMajorRadius();
		const Real ly = fabsf( dy * c - dx * s ) - g.getMinorRadius();
		const Real ex = lx > 0.0f ? lx : 0.0f, ey = ly > 0.0f ? ly : 0.0f;
		d = sqrtf( ex * ex + ey * ey );
	}
	else
		d = sqrtf( dx * dx + dy * dy ) - g.getMajorRadius();
	Real reach = obj->getGeometryInfo().getBoundingCircleRadius() + 2.0f * PATHFIND_CELL_SIZE_F;
	if ( reach < 3.0f * PATHFIND_CELL_SIZE_F )
		reach = 3.0f * PATHFIND_CELL_SIZE_F;
	if ( getenv( "CSE_RA3_SLAUGHTER_LOG" ) != nullptr && getenv( "CSE_RA3_SLAUGHTER_LOG" )[0] == '1' )
		fprintf( stderr, "[ra3slaughter] f=%u near %s %u: %.1f from the footprint, reach %.1f -> %s\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), d, reach, d <= reach ? "in" : "not");
	return d <= reach;
}

/// (F6) 15 UnitAIEnterGoalState (enter 8022B0, update 7F49B0, cleanup 7F5910, fsurvey.c, E1): no goal: failure; the
/// goal's entry point (6FDB80); the AI's link to the goal (its +884's +96 = the goal's id, 73B320) and the goal's flag
/// (its +540's +64 bit 2); the child 802190 with the goal and that point (the angle FLT_MAX); status 97 ENTERING_GOAL on;
/// the child's default state. Its update: the child's. Its cleanup: the link and the flag off, status 97 off, the child
/// deleted. Condition 7F2430 -> 77 (F9: ours too, CSE_RA3_GARRISON_OLD=1: 0). The link is what its path does not see (ignoreObstacle), the flag that
/// its locomotor may go into the footprint (setAllowInvalidPosition); the point is entryPointOf (6FDB80). It goes in as they touch
/// (751460: RA3OpenContain::onCollide). The goal is not told that it comes (54's enter, 7F6E70, does that), and what is ignored goes with 15, in 54
/// too. CSE_RA3_ENTER_TELL_OLD=1: told, and in 54 still ignored
class RA3EnterGoalState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EnterGoalState, "RA3EnterGoalState" )
public:
	RA3EnterGoalState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_entryToClear( INVALID_ID ) { }
	virtual StateReturnType onEnter() override
	{
		m_entryToClear = INVALID_ID;
		Object *obj = getMachineOwner();
		Object *goal = getMachineGoalObject();
		if ( goal == nullptr )
			return STATE_FAILURE;
		if ( ContainModuleInterface *contain = tellsGoal() ? goal->getContainFor( obj, TRUE ) : nullptr )
		{
			contain->onObjectWantsToEnterOrExit( obj, WANTS_TO_ENTER );
			m_entryToClear = goal->getID();
		}
		if ( AIUpdateInterface *ai = obj->getAI() )
		{
			// CustomSageEngine (rules 4, E266 12-16, the fifth cycle's no. 2: ENTER_AIRFIELD; R52TA-7: 7F5850) an aircraft parked at its
			// airfield: the airfield, not the aircraft (ra3EnterIgnored); CSE_RA3_ENTER_AIRFIELD_OLD=1: the goal, as before
			ai->ignoreObstacle( ra3EnterIgnored( goal ) );
			if ( RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
				loco->setAllowInvalidPosition( true );
		}
		RA3WeaponStatuses::set( obj, "ENTERING_GOAL", TRUE );
		return enterChild();
	}
	virtual StateReturnType update() override
	{
		const StateReturnType r = updateChild();
		// CustomSageEngine (rules 4, E216 12-08 (phase B 12-09), 9-3 SLAUGHTER; CSE_RA3_SLAUGHTER_NEAR_OLD=1 only) the child failed (its move ended short of the building):
		// one a Red Alert 3 SlaughterHordeContain takes (ra3CanAlwaysEnter: under its gate only) is taken there when it is near
		// (ra3NearFootprint above); else the failure as before
		if ( r == STATE_FAILURE )
			if ( Object *goal = getMachineGoalObject() )
				if ( ContainModuleInterface *contain = goal->getContainFor( getMachineOwner() ) )
				{
					Object *obj = getMachineOwner();
					if ( RA3OpenContain::canAlwaysEnter( contain, obj ) && ra3NearFootprint( obj, goal ) )
					{
						contain->addToContain( obj );
						if ( obj->isEffectivelyDead() || obj->getContainedBy() == goal )
							return STATE_SUCCESS;
					}
				}
		return r;
	}
	virtual void onExit( StateExitType status ) override
	{
		releaseChild();
		Object *obj = getMachineOwner();
		RA3WeaponStatuses::set( obj, "ENTERING_GOAL", FALSE );
		if ( AIUpdateInterface *ai = obj->getAI() )
		{
			if ( !in54() || !tellsGoal() )	// (7F5910: always)
				ai->ignoreObstacle( nullptr );
			if ( !( ra3EnterAirfieldRouteOn() && in54() ) || parkedByFlag() )		// (7F5910: always)
				if ( RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
					loco->setAllowInvalidPosition( false );
		}
		if ( m_entryToClear != INVALID_ID && !in54() )	// (S-C1) as the ignored object
			if ( Object *goal = TheGameLogic->findObjectByID( m_entryToClear ) )
				if ( ContainModuleInterface *contain = goal->getContainFor( obj ) )
					contain->onObjectWantsToEnterOrExit( obj, WANTS_NEITHER );
		m_entryToClear = INVALID_ID;
	}
protected:
	/// (8022B0, E1) its machine may not pick, so the move, which knows the place alone, goes right to where the thing entered is
	virtual void prepareChild( SageChildMachine *child ) override
	{
		SageState::prepareChild( child );
		if ( const Object *goal = getMachineGoalObject() )
			if ( RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_ENTRY_POINT_OLD") ) )
			{
				const Coord3D at = entryPointOf( goal );
				child->setGoalPoint( &at, FLT_MAX );
			}
		if ( mayAdjustOn() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_NESTED_MOVE_OBJECT_OLD") ) )
			child->setFlags( child->getFlags() | CHILD_NO_PICK );
	}
	virtual void xfer( Xfer *xfer ) override
	{
		SageState::xfer( xfer );
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferObjectID( &m_entryToClear );
	}
private:
	static Bool tellsGoal() { return !stateOf112( CSE_LOGIC_ENV("CSE_RA3_ENTER_TELL_OLD") ); }
	ObjectID m_entryToClear;	///< (Generals' AIEnterState's) the goal told the unit wants in
	/// (S-C1) inside 54's child (803EC0's 15): the ignored object and the goal's "wants to enter" are 54's, its cleanup
	/// takes them off (the original's 15 takes off its own link only, 7F5910)
	Bool in54()
	{
		const SageChildMachine *m = dynamic_cast<const SageChildMachine *>( getMachine() );
		return m != nullptr && ( m->getDef() == &ENTER54_MACHINE || m->getDef() == &ENTER54_WAIT_MACHINE );
	}
};
RA3EnterGoalState::~RA3EnterGoalState() { }

/// (F6) 802190's 2000 UnitAICanEnterState (enter 8805C0: go on; update 7F4CB0, fsurvey.c, E1): the owner and the goal
/// there and the owner's container the goal: success (-> 9998), else failure (-> 1: the move again). Ours as the
/// original. CSE_RA3_ENTER_RADIUS_OLD=1: and (Generals' AIEnterState after its move: where no collision is made, the map's border) within
/// the goal's radius it is put into the goal's contain
class RA3CanEnterState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CanEnterState, "RA3CanEnterState" )
public:
	RA3CanEnterState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return STATE_CONTINUE; }
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		Object *goal = getMachineGoalObject();
		if ( goal == nullptr )
			return STATE_FAILURE;
		if ( insideOf( obj ) == goal )
			return STATE_SUCCESS;
		// CustomSageEngine (rules 4, E216 12-08 (phase B 12-09), 9-3 SLAUGHTER; CSE_RA3_SLAUGHTER_NEAR_OLD=1 only) one a Red Alert 3 SlaughterHordeContain takes (ra3CanAlwaysEnter: under its
		// gate only) is taken where its move ended by the building (ra3NearFootprint above)
		if ( ContainModuleInterface *contain = goal->getContainFor( obj ) )
			if ( RA3OpenContain::canAlwaysEnter( contain, obj ) && ra3NearFootprint( obj, goal ) )
			{
				contain->addToContain( obj );
				if ( obj->isEffectivelyDead() || obj->getContainedBy() == goal )
					return STATE_SUCCESS;
			}
		const Real dx = obj->getPosition()->x - goal->getPosition()->x;
		const Real dy = obj->getPosition()->y - goal->getPosition()->y;
		const Real radius = goal->getGeometryInfo().getGeomType() == GEOMETRY_BOX ? goal->getGeometryInfo().getMinorRadius()
			: goal->getGeometryInfo().getMajorRadius();
		// (7F4CB0: inside it or not, nothing else; they touch, 751460, or it tries again)
		const Bool byTouch = RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_ENTER_RADIUS_OLD") );
		if ( !byTouch && dx * dx + dy * dy < radius * radius )
		{
			const Bool heliBoardOld = CSE_LOGIC_ENV("CSE_RA3_HELI_TRANSPORT_BOARD_OLD") && CSE_LOGIC_ENV("CSE_RA3_HELI_TRANSPORT_BOARD_OLD")[0] == '1';
			static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
			if ( !heliBoardOld && RA3Pathfinder::ra3Rules4Game() && goal->isKindOf( KINDOF_AIRCRAFT ) &&
			     !( parked >= 0 && RA3WeaponStatuses::isOn( goal, parked ) ) &&
			     !RA3JetAIUpdate::ra3TakesBoarders( goal ) &&
			     ( goal->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) || goal->isSignificantlyAboveTerrain() ) )
				return STATE_CONTINUE;
			if ( ContainModuleInterface *contain = goal->getContainFor( obj ) )
			{
				contain->addToContain( obj );
				if ( obj->getContainedBy() == goal )
					return STATE_SUCCESS;
			}
		}
		PerfStats::count( PerfStats::CNT_ENTER_LOOP );	// (e14_s56) -perfReport (reads only): -> 1, a new 85
		return STATE_FAILURE;
	}
	virtual void onExit( StateExitType status ) override { }
};
RA3CanEnterState::~RA3CanEnterState() { }

/// 38 UnitAIExitGoalState (vtable C54D88, E1: enter 802450, update 7F49B0, exit 7F5980) and its machine 802370. No goal, or the goal no contain:
/// failure. Else the memory of the last order goes (6D94B0), the contain gives his way out (its exit's vt+104), he is told of (vt+64 with 1),
/// taken out (vt+160) and put at its first place, colliding with nothing for two seconds (727980); his machine goes to its last one.
/// The exit: he wants neither (vt+64 with 2), the root's goal none, the machine gone. Here the goal goes only while it is still the container: an
/// order that comes now has its own there already. CSE_RA3_EXIT_ATONCE_OLD=1: Zero Hour's AIExitState, by a door, when it is free
class RA3ExitGoalState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ExitGoalState, "RA3ExitGoalState" )
public:
	RA3ExitGoalState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_entryToClear( INVALID_ID ),
		m_exited( FALSE ) { }
	virtual StateReturnType onEnter() override
	{
		m_entryToClear = INVALID_ID;
		m_exited = FALSE;
		Object *goal = getMachineGoalObject();
		ContainModuleInterface *contain = goal ? goal->findContainingModule( getMachineOwner() ) : nullptr;
		if ( contain == nullptr )
			return STATE_FAILURE;
		// (6D94B0) CSE_RA3_DUPCMD_FORGET_OLD=1: not
		if ( AIUpdateInterface *ai = getMachineOwner()->getAI() )
			RA3AIUpdateInterface::fromAI(ai)->ra3DupForgetB3();	// (rules 4 only: E11's review F)
		contain->onObjectWantsToEnterOrExit( getMachineOwner(), WANTS_TO_EXIT );
		m_entryToClear = goal->getID();
		if ( RA3JetAIUpdate::of( goal ) != nullptr && SageFsm::nativeRow( goal, 54 ) &&
			RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_EXIT_BELOW_OLD") ) )
			// (802450 and 768C90, E1: out of an aircraft as out of any transport: nothing to collide with for two seconds, his place taken before the next
			// looks for one) CSE_RA3_EXIT_UNDER_AIR_OLD=1: neither
			return stateOf112( CSE_LOGIC_ENV("CSE_RA3_EXIT_UNDER_AIR_OLD") ) ? outAtOnce( goal, contain, FALSE ) : outBelow( goal, contain );
		if ( RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_EXIT_ATONCE_OLD") ) )
		{
			const Bool garrison = dynamic_cast<RA3GarrisonContain *>( contain ) != nullptr;
			if ( garrison || dynamic_cast<RA3TransportContain *>( contain ) != nullptr )
				return outAtOnce( goal, contain, garrison );
			// (802450, E1: whatever holds him; all the others have the garrison's 7674B0 at vt+104) CSE_RA3_EXIT_ANY_OLD=1: by the door
			if ( dynamic_cast<RA3OpenContain *>( contain ) != nullptr && stateOf112( CSE_LOGIC_ENV("CSE_RA3_EXIT_ANY_OLD") ) )
				return outAtOnce( goal, contain, TRUE );
		}
		return STATE_CONTINUE;
	}
	/// 802450, E1: he is out before the state's enter is over, so each of them takes the place nearest to it that those told before him have left,
	/// in the order they went in (751630). From its middle: a transport's (768C90) to the nearest place he may stand, as high as that is; a
	/// building's (7674B0) to where it sends them, else as the transport's. He collides with nothing for two seconds (727980).
	/// CSE_RA3_EXIT_ATONCE_OLD=1: by the door, each at his own next update: in the order of their numbers
	StateReturnType outAtOnce( Object *goal, ContainModuleInterface *contain, Bool garrison )
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		RA3Pathfinder *grid = RA3Pathfinder::get();
		Coord3D from = *goal->getPosition(), to = from;
		ExitInterface *door = contain->getContainExitInterface();
		const Coord3D *rally = garrison && door != nullptr ? door->getRallyPoint() : nullptr;
		if ( rally != nullptr )
			to = *rally;
		else
			grid->adjustExitPoint( obj, ai->getPathfindLocoProps(), &to );
		PathfindLayerEnum layer = goal->getLayer();
		if ( !garrison )
		{
			Real water = 0.0f;
			layer = TheTerrainLogic->getHighestLayerForDestination( &to );
			to.z = TheTerrainLogic->isUnderwater( to.x, to.y, &water ) ? water : TheTerrainLogic->getLayerHeight( to.x, to.y, layer );
			from.z = to.z;
		}
		contain->removeFromContain( obj, FALSE );
		obj->setPosition( &from );
		obj->setOrientation( goal->getOrientation() );
		obj->setLayer( layer );
		grid->addObjectToPathfindMap( obj );
		ai->setIgnoreCollisionTime( 2 * LOGICFRAMES_PER_SECOND );
		m_exited = TRUE;
		getMachine()->setGoalPosition( &to );
		const StateReturnType result = enterChild();
		grid->updateGoal( obj, &to, TheTerrainLogic->getLayerForDestination( &to ) );		// (his: the next one looks for another)
		return result;
	}
	/// 802450 with TransportContain's vt+104 (768C90), E1: out as the state begins, wherever the aircraft is: a place that has room for him
	/// is looked for from under it, he is put under it as high as that place is (the water's, else its layer's), facing as it does, and
	/// goes to that place
	StateReturnType outBelow( Object *goal, ContainModuleInterface *contain )
	{
		Object *obj = getMachineOwner();
		Coord3D at = *goal->getPosition();
		Coord3D place = at;
		if ( obj->getAI() != nullptr )
			TheAI->pathfinder()->adjustDestination( obj, obj->getAI()->getPathfindLocoProps(), &place );
		const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination( &place );
		Real water = 0.0f;
		place.z = TheTerrainLogic->isUnderwater( place.x, place.y, &water ) ? water : TheTerrainLogic->getLayerHeight( place.x, place.y, layer );
		at.z = place.z;
		contain->removeFromContain( obj, FALSE );
		obj->setPosition( &at );
		obj->setOrientation( goal->getOrientation() );
		obj->setLayer( layer );
		TheAI->pathfinder()->addObjectToPathfindMap( obj );
		m_exited = TRUE;
		getMachine()->setGoalPosition( &place );
		return enterChild();
	}
	virtual StateReturnType update() override
	{
		if ( m_exited )
			return updateChild();
		Object *obj = getMachineOwner();
		Object *goal = getMachineGoalObject();
		if ( goal == nullptr )
			return STATE_FAILURE;
		const AIUpdateInterface *goalAI = goal->getAI();
		if ( goalAI && goalAI->getAiFreeToExit( obj ) == WAIT_TO_EXIT )
			return STATE_CONTINUE;
		ContainModuleInterface *goalContain = goal->findContainingModule( obj );
		ExitInterface *door = goalContain ? goalContain->getContainExitInterface() : nullptr;
		if ( door == nullptr )
			return STATE_FAILURE;
#if !RETAIL_COMPATIBLE_CRC
		if ( goal->isEffectivelyDead() )
			return STATE_FAILURE;
#endif
		if ( door->isExitBusy() )
			return STATE_CONTINUE;
		const ExitDoorType exitDoor = door->reserveDoorForExit( obj->getTemplate(), obj );
		if ( exitDoor == DOOR_NONE_AVAILABLE )
			return STATE_FAILURE;
		StateMachine *machine = getMachine();
		const StateID me = getID();
		door->exitObjectViaDoor( obj, exitDoor );
		if ( machine->getCurrentStateID() != me )
			return STATE_CONTINUE;
		// (Command & Conquer 3, 5988F7) a squad whose members come out one after another: not all out yet
		if ( obj->getContainedBy() != nullptr && RA3HordeContain::enterOn() && RA3HordeContain::of( obj ) != nullptr )
			return STATE_CONTINUE;
		m_exited = TRUE;
		machine->setGoalPosition( obj->getPosition() );
		return enterChild();
	}
	virtual void onExit( StateExitType status ) override
	{
		releaseChild();
		Object *obj = getMachineOwner();
		if ( m_entryToClear != INVALID_ID )
		{
			if ( Object *goal = TheGameLogic->findObjectByID( m_entryToClear ) )
				if ( ContainModuleInterface *contain = goal->findContainingModule( obj ) )
					contain->onObjectWantsToEnterOrExit( obj, WANTS_NEITHER );
			const Object *goal = getMachineGoalObject();
			if ( goal && goal->getID() == m_entryToClear )
				getMachine()->setGoalObject( nullptr );
		}
		m_entryToClear = INVALID_ID;
		m_exited = FALSE;
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		SageState::prepareChild( child );
		child->setGoalObject( nullptr );
		child->setGoalPosition( getMachineGoalPosition() );
	}
	virtual void xfer( Xfer *xfer ) override
	{
		SageState::xfer( xfer );
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferObjectID( &m_entryToClear );
		xfer->xferBool( &m_exited );
	}
private:
	ObjectID m_entryToClear;	///< the container told the unit wants out
	Bool m_exited;					///< out through the door: the child runs
};
RA3ExitGoalState::~RA3ExitGoalState() { }

/// 28 UnitAIAIMoveToAndEvacuateState (vtable C554B0, E1: enter 7F6AF0, update 7F49B0, exit 7F73C0) and its machine 803590, at the root's point. (The
/// angle 7F6AF0 hands on, the root's +84, its 1 takes from the order itself: RA3UnitMoveToGoalState.) Nothing is locked: any order breaks it off
class RA3MoveToAndEvacuateState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoveToAndEvacuateState, "RA3MoveToAndEvacuateState" )
public:
	RA3MoveToAndEvacuateState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return enterChild(); }
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override { releaseChild(); }
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		SageState::prepareChild( child );
		child->setGoalObject( nullptr );
		child->setGoalPosition( getMachineGoalPosition() );
	}
};
RA3MoveToAndEvacuateState::~RA3MoveToAndEvacuateState() { }

/// 803590's 108 UnitAIAIEvacuateState (vtable C51360, E1: enter 7EEB00, 0; update 7EEB10): no contain: failure; else its vt+136 (751630) by whoever gave
/// the unit its last order: all out, done. CSE_RA3_EVACUATE108_OLD=1: by an order to the unit itself, and its team counted as active (Zero Hour's)
class RA3EvacuateState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EvacuateState, "RA3EvacuateState" )
public:
	RA3EvacuateState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return STATE_CONTINUE; }
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		AIUpdateInterface *ai = obj->getAI();
		if ( obj->getContain() == nullptr || ai == nullptr )
			return STATE_FAILURE;
		if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_EVACUATE108_OLD") ) )
		{
			obj->getContain()->orderAllPassengersToExit( ai->getLastCommandSource(), FALSE );
			return STATE_SUCCESS;
		}
		ai->aiEvacuate( FALSE, ai->getLastCommandSource() );
		if ( obj->getTeam() )
			obj->getTeam()->setActive();
		return STATE_SUCCESS;
	}
	virtual void onExit( StateExitType status ) override { }
};
RA3EvacuateState::~RA3EvacuateState() { }

State *makeEnterGoal( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3EnterGoalState)( machine, def ); }
State *makeCanEnter( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3CanEnterState)( machine, def ); }
State *makeExitGoal( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3ExitGoalState)( machine, def ); }
State *makeMoveToAndEvacuate( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3MoveToAndEvacuateState)( machine, def ); }
State *makeEvacuate( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3EvacuateState)( machine, def ); }

/// 802190's 1 and 2000 (their tables C5... in state_defs_r20.tsv): 7FDDF0 -> 9999
const SageFsm::CondDef ENTER_CONDS[] = { { &cannotEnter, (StateID)EXIT_MACHINE_WITH_FAILURE, 0, "cannot enter" } };

/// 802190 EnterGoalStateMachine (state_defs_r20.tsv, the original's order: 1 the default)
const SageFsm::StateDef ENTER_GOAL_ROWS[] =
{
	{ 1,    "UnitAIMoveToGoalState", &makeMoveToGoal, 0, 2000, EXIT_MACHINE_WITH_FAILURE, ENTER_CONDS, 1, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 2000, "UnitAICanEnterState",   &makeCanEnter,   0, EXIT_MACHINE_WITH_SUCCESS, 1, ENTER_CONDS, 1, nullptr, 0 },
};
const SageFsm::MachineDef ENTER_GOAL_MACHINE =
{
	"EnterGoalStateMachine", 0x802190, ENTER_GOAL_ROWS, (UnsignedShort)( sizeof(ENTER_GOAL_ROWS) / sizeof(ENTER_GOAL_ROWS[0]) )
};

/// 802370 ExitGoalStateMachine (state_defs_r20.tsv)
const SageFsm::StateDef EXIT_GOAL_ROWS[] =
{
	{ 1, "UnitAIMoveToGoalState", &makeMoveToGoal, 0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::MachineDef EXIT_GOAL_MACHINE =
{
	"ExitGoalStateMachine", 0x802370, EXIT_GOAL_ROWS, (UnsignedShort)( sizeof(EXIT_GOAL_ROWS) / sizeof(EXIT_GOAL_ROWS[0]) )
};

/// 803590 MoveToAndEvacuateStateMachine (state_defs_r20.tsv, the original's order: 1 the default)
const SageFsm::StateDef MOVE_TO_AND_EVACUATE_ROWS[] =
{
	{ 1,   "UnitAIMoveToGoalState", &makeMoveToGoal, 0, 108, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 108, "UnitAIAIEvacuateState", &makeEvacuate,   0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef MOVE_TO_AND_EVACUATE_MACHINE =
{
	"MoveToAndEvacuateStateMachine", 0x803590, MOVE_TO_AND_EVACUATE_ROWS,
	(UnsignedShort)( sizeof(MOVE_TO_AND_EVACUATE_ROWS) / sizeof(MOVE_TO_AND_EVACUATE_ROWS[0]) )
};

/// root 15's condition 7F2430 before buildGarrisonRows (810BD0, E1: -> 77, ENTER_ROOT_CONDS_77)
const SageFsm::CondDef ENTER_ROOT_CONDS[] = { { &insideGoal, ra3Of( AI_IDLE ), 0, "inside goal" } };

/// (F6) mode 7's rows (810BD0, E1: 15 success 77 (buildGarrisonRows) failure 0; 38 and 28 0 and 0); param the
/// AIStateType (the neutral state when CSE_FSM_ONLY leaves one out). Put into UNIT_ROOT by buildEnterExitRows
const SageFsm::StateDef ENTER_EXIT_ROWS[] =
{
	{ ra3Of( AI_ENTER ), "UnitAIEnterGoalState", &makeEnterGoal, (Int)AI_ENTER, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ),
		ENTER_ROOT_CONDS, 1, &ENTER_GOAL_MACHINE, 0 },
	{ ra3Of( AI_EXIT ), "UnitAIExitGoalState", &makeExitGoal, (Int)AI_EXIT, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ),
		nullptr, 0, &EXIT_GOAL_MACHINE, 0 },
	{ ra3Of( AI_MOVE_AND_EVACUATE ), "UnitAIAIMoveToAndEvacuateState", &makeMoveToAndEvacuate, (Int)AI_MOVE_AND_EVACUATE,
		ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, &MOVE_TO_AND_EVACUATE_MACHINE, 0 },
};

//-------------------------------------------------------------------------------------------------
// (rules 4, S-C1 = SM-07; IDA round 34 R34-41, claude_docs/r34_results_E.md: the rows E1 ms32, the condition tables
// C581E8 / C581B4 / C58184 dword by dword E2, the condition functions E2, 3000's frames E2; R34-36,
// r34_results_B_p4.md: 3000's class E1) 54 UnitAIMoveToGoalAndEnterState (810BD0's root row: success 77, failure 0, no
// conditions; enter 7F6E70, cleanup 7F6F90) and its child 803EC0 MoveToGoalAndEnterStateMachine (built by 804170):
// 1 MoveToGoal (803CB0) -> 15, C581E8 {7FDDF0 -> 103, 7FDC60(157) -> 83, 7F6DB0 -> 3000}; 15 EnterGoal (802190) ->
// 9998, C581B4 {7F2430 -> 9998, 7FDC60(157) -> 83}; 83 SetGoalPositionToTarget (7EF210) -> 1; 103 ResetEnter (7EF010)
// -> 84; 84 MoveToGoal -> 9999 both ways; 3000 CaptureOverTime -> 3001 both ways; 3001 MoveToGoal -> 15, C58184
// {7FDDF0 -> 103, 7FDC60(157) -> 83}. The player's enter (MSG_ENTER) and the AI's (RA3Orders::aiEnter) go to it
// (command 61 -> 796E70 -> setState(54), E1; the user's t33c-new and T4, E3): AIUpdateInterface::privateEnter in a
// machine with this row. No counter: an IMMOBILE goal is waited for once at most (3001 has no 7F6DB0, 7FDC60 is false
// for it); 802190's 1 <-> 2000 has no bound. 796E70's first question 717410 (E1: not IMMOBILE, not disabled unless by
// TEMPORARILY_BUSY alone, no DEPLOYED SIEGE_TOWER) is privateEnter's isMobile(). Its last step, the order 75 to what is
// entered (71BAC0 -> 6D9780, 68), is made for an aircraft (RA3JetAIUpdate::ra3CallTransport); for a SHIP see the rows
// 1.12 has and these roots have not, above ROOT_ROWS. Its event 27 (76D930) is a voice. The jets' own way in: RA3JetAIUpdate::
// privateEnter. Who may not go in walks up to it and the child's 15 fails (CSE_RA3_ENTER_UNASKED_OLD).
// CSE_RA3_ENTER54_OLD=1: no 54, the enter goes to 15 as before; CSE_RA3_CAPTURE_WAIT_OFF=1: 7F6DB0 never true
//-------------------------------------------------------------------------------------------------

/// (S-C1) CSE_RA3_ENTER54_OLD=1: no 54 in UNIT_ROOT (the enter goes to 15, as before)
Bool enter54Old()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ENTER54_OLD") && CSE_LOGIC_ENV("CSE_RA3_ENTER54_OLD")[0] == '1';
	return old;
}

/// (S-C1) CSE_RA3_CAPTURE_WAIT_OFF=1: 7F6DB0 never true (an engineer does not wait)
Bool captureWaitOff()
{
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_CAPTURE_WAIT_OFF") && CSE_LOGIC_ENV("CSE_RA3_CAPTURE_WAIT_OFF")[0] == '1';
	return off;
}

/// (S-C1) 7FDC60 alone (E2 7FDC60-7FDD08; the tables' argument 157): no goal object, or an IMMOBILE one: false; the
/// goal's XY distance from the machine's point squared above 0.16 times its XY distance from the owner squared
/// (strictly): status 157 RESET_GOAL_POSITION on when the argument is not 0 (1's cleanup takes it off), true.
/// (resetGoalTaken is 7FDD10: the minimum range first)
Bool goalMovedAway( State *state, Int arg )
{
	Object *obj = state->getMachineOwner();
	const Object *target = goalOf( state );
	if ( target == nullptr || target->isKindOf( KINDOF_IMMOBILE ) )
		return false;
	const Coord3D *t = target->getPosition();
	const Coord3D *at = SageStateKernel::point( *state->getMachine() );
	const Coord3D *o = obj->getPosition();
	const Real mx = t->x - at->x, my = t->y - at->y, ox = t->x - o->x, oy = t->y - o->y;
	if ( !( mx * mx + my * my > 0.16f * ( ox * ox + oy * oy ) ) )
		return false;
	if ( arg != 0 )
		RA3WeaponStatuses::set( obj, "RESET_GOAL_POSITION", TRUE );
	return true;
}

/// 7F6DB0 (E1) for an owner and its goal: not in a campaign (4D5400: the game's mode, 5 to 8); the owner CAN_CAPTURE (KindOf 70); the AI
/// settings' CaptureWaitTime not 0; the goal a STRUCTURE and an enemy (6FB8D0); CaptureWaitDistance squared above the way between them squared
/// (718CB0: wayToShapes). CSE_RA3_CAPTURE_WAY_OLD=1: the goal's shapes touch an upright cylinder round the owner of its bounding circle's radius
/// plus CaptureWaitDistance (9969C0's test)
/// 718CB0 (E1), level: to each of the goal's shapes, taken as a box whatever it is, from its middle, less the owner's bounding circle's radius and
/// the shape's half on that side; off a corner the half is the box's extent along the line between the two (so a corner counts as nearer than it
/// is). The least of them, not below 0; 0 over a shape
static Real wayToShapes( const Object *goal, const Object *obj )
{
	const GeometryInfo &geometry = goal->getGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf( geometry );
	const Coord3D *at = obj->getPosition();
	const Real own = obj->getGeometryInfo().getBoundingCircleRadius();
	Real least = 9999999.0f;
	for ( Int i = 0; i < RA3ShapeTest::shapeCount( goal ); ++i )
	{
		RA3ShapeTest::Placed shape;
		RA3ShapeTest::placeForLine( goal, i, shape );
		const Real major = shape.major;
		const Real minor = shapes != nullptr && !shapes->empty() ? ( *shapes )[i].minorRadius : geometry.getMinorRadius();
		const Real dx = at->x - shape.x, dy = at->y - shape.y;
		const Real along = fabs( dx * shape.c + dy * shape.s ), across = fabs( dy * shape.c - dx * shape.s );
		Real way, half;
		if ( major > along )
		{
			if ( minor > across )
				return 0.0f;
			way = across;
			half = minor;
		}
		else if ( minor > across )
		{
			way = along;
			half = major;
		}
		else
		{
			way = sqrtf( dx * dx + dy * dy );
			half = way > 0.0f ? ( along * major + across * minor ) / way : 0.0f;
		}
		least = std::min( least, way - ( own + half ) );
	}
	return std::max( least, 0.0f );
}
Bool captureWaitNearFor( const Object *obj, const Object *goal )
{
	if ( captureWaitOff() || obj == nullptr || goal == nullptr || TheAI == nullptr )
		return false;
	if ( TheGameLogic->getGameMode() == GAME_SINGLE_PLAYER )	// (R35-27: no wait in a campaign)
		return false;
	if ( !RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CAN_CAPTURE ) ||
	     SageUnitAISettings::get().m_captureWaitTime == 0.0f )
		return false;
	if ( !goal->isKindOf( KINDOF_STRUCTURE ) || obj->getRelationship( goal ) != ENEMIES )
		return false;
	const Real within = SageUnitAISettings::get().m_captureWaitDistance;
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_CAPTURE_WAY_OLD") ) )
	{
		const Real way = wayToShapes( goal, obj );
		return within * within > way * way;
	}
	return RA3ShapeTest::extentsTest( goal, *obj->getPosition(), obj->getGeometryInfo().getBoundingCircleRadius() + within );
}

/// (S-C1) 7F6DB0 as the condition of 803EC0's 1 (-> 3000)
Bool captureWaitNear( State *state, Int arg )
{
	return captureWaitNearFor( state->getMachineOwner(), goalOf( state ) );
}

/// 54 UnitAIMoveToGoalAndEnterState (vtable C55608, E1: enter 7F6E70, update 7F49B0, exit 7F6F90): no goal: failure; the machine 803EC0 with the
/// goal and its point (6FDB80: entryPointOf, as high as the ground or the bridge is there), no angle; 7F6DB0 true now: it starts at 3000 (6017E0:
/// ENTER54_WAIT_MACHINE has 3000 first); the obstacle to ignore the goal (6D96F0); the goal told that he wants in (6FDB00, vt+64 with 0). The exit:
/// told no more (vt+64 with 2), the machine gone, no obstacle ignored. 15 inside it leaves those two to it (RA3EnterGoalState::onExit)
/// Which of the goal's containers is told (6FDB00, E1, in 54's enter and exit and 103): one that takes him before the first of them, as 15's.
/// CSE_RA3_ENTER54_CONTAIN_OLD=1: always the first
static ContainModuleInterface *containerToTell( const Object *goal, const Object *obj )
{
	return stateOf112( CSE_LOGIC_ENV("CSE_RA3_ENTER54_CONTAIN_OLD") ) ? goal->getContainFor( obj ) : goal->getContain();
}
class RA3MoveToGoalAndEnterState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoveToGoalAndEnterState, "RA3MoveToGoalAndEnterState" )
public:
	RA3MoveToGoalAndEnterState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ),
		m_entryToClear( INVALID_ID ), m_waitFirst( FALSE ) { }
	virtual const SageFsm::MachineDef *childDef() override { return m_waitFirst ? &ENTER54_WAIT_MACHINE : &ENTER54_MACHINE; }
	virtual StateReturnType onEnter() override
	{
		m_entryToClear = INVALID_ID;
		m_waitFirst = FALSE;
		Object *obj = getMachineOwner();
		Object *goal = getMachineGoalObject();
		if ( goal == nullptr )
			return STATE_FAILURE;
		m_waitFirst = captureWaitNearFor( obj, goal );
		if ( AIUpdateInterface *ai = obj->getAI() )
		{
			const Bool route = ra3EnterAirfieldRouteOn() && !parkedByFlag();
			ai->ignoreObstacle( route ? ra3EnterIgnored( goal ) : goal );
			if ( route && ai->getIgnoredObstacleID() != goal->getID() )
				if ( RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
					loco->setAllowInvalidPosition( true );
		}
		if ( ContainModuleInterface *contain = containerToTell( goal, obj ) )
		{
			contain->onObjectWantsToEnterOrExit( obj, WANTS_TO_ENTER );
			m_entryToClear = goal->getID();
		}
		return enterChild();
	}
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		if ( m_entryToClear != INVALID_ID )
			if ( Object *goal = TheGameLogic->findObjectByID( m_entryToClear ) )
				if ( ContainModuleInterface *contain = containerToTell( goal, obj ) )
					contain->onObjectWantsToEnterOrExit( obj, WANTS_NEITHER );
		m_entryToClear = INVALID_ID;
		releaseChild();
		if ( AIUpdateInterface *ai = obj->getAI() )
		{
			ai->ignoreObstacle( nullptr );
			if ( ra3EnterAirfieldRouteOn() )
				if ( RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() )
					loco->setAllowInvalidPosition( false );
		}
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		Object *goal = getMachineGoalObject();
		child->setGoalObject( goal );
		if ( goal != nullptr )
		{
			Coord3D at = entryPointOf( goal );
			if ( RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_ENTRY_POINT_OLD") ) )
			{
				const Int layer = RA3Pathfinder::get()->ra3PointLayer( at );
				at.z = TheTerrainLogic->getLayerHeight( at.x, at.y, layer >= 2 ? (PathfindLayerEnum)layer : LAYER_GROUND );
			}
			child->setGoalPoint( &at, FLT_MAX );
		}
	}
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferObjectID( &m_entryToClear );
		xfer->xferBool( &m_waitFirst );	// (before the child: which rows it is made of when loaded)
		SageState::xfer( xfer );
	}
private:
	ObjectID m_entryToClear;	///< the goal told the owner wants in
	Bool m_waitFirst;			///< 7F6DB0 was true as it entered: the child starts at 3000
};
RA3MoveToGoalAndEnterState::~RA3MoveToGoalAndEnterState() { }

/// (S-C1) 803EC0's 83 UnitAISetGoalPositionToTargetState (C51B68; enter 7EF210, R34-41 sec. 4, E1): no goal: failure;
/// the machine's point the goal's position, its angle kept (Goal_setPoint with +84); success at once (its enter returns
/// -1). (8036B0's 84 has the same enter, but RA3SetGoalToTargetState succeeds in its update a frame later: left as it is)
class RA3SetGoalPosNowState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SetGoalPosNowState, "RA3SetGoalPosNowState" )
public:
	RA3SetGoalPosNowState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		const Object *goal = getMachineGoalObject();
		if ( goal == nullptr )
			return STATE_FAILURE;
		if ( SageChildMachine *child = dynamic_cast<SageChildMachine *>( getMachine() ) )
			child->setGoalPoint( goal->getPosition(), child->getAngle() );
		else
			getMachine()->setGoalPosition( goal->getPosition() );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3SetGoalPosNowState::~RA3SetGoalPosNowState() { }

/// 803EC0's 103 UnitAIResetEnterState (vtable C51A28, E1: enter 7EF010): no goal: success; else the goal told that he no longer comes (6FDB00,
/// vt+64 with 2) and no obstacle ignored (6D96F0). The machine's +124 it sets is set already (60D7C0). Success: 84 walks to the point, then 9999
class RA3ResetEnterState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ResetEnterState, "RA3ResetEnterState" )
public:
	RA3ResetEnterState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		if ( Object *goal = getMachineGoalObject() )
		{
			if ( ContainModuleInterface *contain = containerToTell( goal, obj ) )
				contain->onObjectWantsToEnterOrExit( obj, WANTS_NEITHER );
			if ( AIUpdateInterface *ai = obj->getAI() )
				ai->ignoreObstacle( nullptr );
		}
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3ResetEnterState::~RA3ResetEnterState() { }

/// 803EC0's 3000 UnitAICaptureOverTimeState (vtable C54A78, E1: enter 801BB0, update 7F4CF0, exit 801C30): CaptureWaitTime (803EC0: its frames cut to a
/// whole number). Enter: status 137 DELAYED_ENTER_STRUCTURE and model condition 218 CAPTURING. Each update one frame fewer, success with none
/// left; and what is taken flashes in the taker's colour with a tick, at once, then after half the time, then half of that, and so on, never less
/// than 3 frames (CSE_RA3_CAPTURE_FLASH_OLD=1: not). Exit: both off; left in the usual way the obstacle to ignore is the goal.
/// Not here: how far it is (AI+504), which 52EFF0 draws over him as a bar
class RA3CaptureOverTimeState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CaptureOverTimeState, "RA3CaptureOverTimeState" )
public:
	RA3CaptureOverTimeState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_left( 0 ), m_gap( 0 ), m_next( 0 ) { }
	virtual StateReturnType onEnter() override
	{
		const Real seconds = TheAI ? SageUnitAISettings::get().m_captureWaitTime : 0.0f;
		const Int frames = (Int)( 15.0 * (double)seconds );
		m_left = frames * LOGICFRAMES_PER_SECOND / 15;
		m_gap = m_left;
		m_next = 0;
		RA3WeaponStatuses::set( getMachineOwner(), "DELAYED_ENTER_STRUCTURE", TRUE );
		getMachineOwner()->setModelConditionState( MODELCONDITION_CAPTURING );
		return m_left > 0 ? STATE_CONTINUE : STATE_SUCCESS;
	}
	virtual StateReturnType update() override
	{
		if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_CAPTURE_FLASH_OLD") ) )
			flash();
		return --m_left > 0 ? STATE_CONTINUE : STATE_SUCCESS;
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		RA3WeaponStatuses::set( obj, "DELAYED_ENTER_STRUCTURE", FALSE );
		obj->clearModelConditionState( MODELCONDITION_CAPTURING );
		if ( status == EXIT_NORMAL )
			if ( AIUpdateInterface *ai = obj->getAI() )
				ai->ignoreObstacle( getMachineGoalObject() );
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 2;		// (2: the flashes)
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferInt( &m_left );
		if ( version >= 2 )
		{
			xfer->xferInt( &m_gap );
			xfer->xferUnsignedInt( &m_next );
		}
	}
	virtual void loadPostProcess() override { }
private:
	void flash()
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if ( now < m_next )
			return;
		m_gap = std::max( 3, m_gap / 2 );
		m_next = now + (UnsignedInt)m_gap;
		const Object *goal = getMachineGoalObject();
		Drawable *shown = goal != nullptr ? goal->getDrawable() : nullptr;
		if ( shown == nullptr )
			return;
		// (529450: 1 + SelectionFlashSaturationFactor x the colour at its highest; flashAsSelected's white is half that factor, RA3UIData::selectionFlash)
		const Real part = SageUnitAISettings::get().m_selectionFlashSaturationFactor * 0.5f;
		RGBColor colour;
		colour.setFromInt( getMachineOwner()->getIndicatorColor() );
		colour.red *= part;
		colour.green *= part;
		colour.blue *= part;
		shown->flashAsSelected( &colour );
		AudioEventRTS tick = TheAudio->getMiscAudio()->m_defectorTimerTickSound;		// (5B0FD0's +36, as 752E20's)
		tick.setObjectID( goal->getID() );
		TheAudio->addAudioEvent( &tick );
	}
	Int m_left;	///< (its +0x24) the frames left
	Int m_gap;	///< (+0x28) from the last flash to the next
	UnsignedInt m_next;	///< (+0x2C) the frame of the next flash
};
RA3CaptureOverTimeState::~RA3CaptureOverTimeState() { }

State *makeMoveToGoalAndEnter( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3MoveToGoalAndEnterState)( machine, def ); }
State *makeSetGoalPosNow( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3SetGoalPosNowState)( machine, def ); }
State *makeResetEnter( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3ResetEnterState)( machine, def ); }
State *makeCaptureOverTime( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3CaptureOverTimeState)( machine, def ); }

/// (S-C1) 803EC0's conditions (C581E8 for 1, C581B4 for 15, C58184 for 3001: E2 dword by dword, in their order)
const SageFsm::CondDef ENTER54_1_CONDS[] = { { &cannotEnter, 103, 0, "cannot enter (7FDDF0)" },
	{ &goalMovedAway, 83, 157, "goal moved away (7FDC60, 157)" }, { &captureWaitNear, 3000, 0, "capture wait near (7F6DB0)" } };
const SageFsm::CondDef ENTER54_15_CONDS[] = { { &insideGoal, (StateID)EXIT_MACHINE_WITH_SUCCESS, 0, "inside goal (7F2430)" },
	{ &goalMovedAway, 83, 157, "goal moved away (7FDC60, 157)" } };
const SageFsm::CondDef ENTER54_3001_CONDS[] = { { &cannotEnter, 103, 0, "cannot enter (7FDDF0)" },
	{ &goalMovedAway, 83, 157, "goal moved away (7FDC60, 157)" } };

/// (S-C1) 803EC0 MoveToGoalAndEnterStateMachine (R34-41 sec. 3: the rows E1 ms32; 1 the default)
const SageFsm::StateDef ENTER54_ROWS[] =
{
	{ 1,    "UnitAIMoveToGoalState",              &makeMoveToGoal,      0, 15, EXIT_MACHINE_WITH_FAILURE, ENTER54_1_CONDS, 3, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 15,   "UnitAIEnterGoalState",               &makeEnterGoal,       0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, ENTER54_15_CONDS, 2, &ENTER_GOAL_MACHINE, 0 },
	{ 83,   "UnitAISetGoalPositionToTargetState", &makeSetGoalPosNow,   0, 1, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 103,  "UnitAIResetEnterState",              &makeResetEnter,      0, 84, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 84,   "UnitAIMoveToGoalState",              &makeMoveToGoal,      0, EXIT_MACHINE_WITH_FAILURE, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 3000, "UnitAICaptureOverTimeState",         &makeCaptureOverTime, 0, 3001, 3001, nullptr, 0, nullptr, 0 },
	{ 3001, "UnitAIMoveToGoalState",              &makeMoveToGoal,      0, 15, EXIT_MACHINE_WITH_FAILURE, ENTER54_3001_CONDS, 2, &MOVE_TO_GOAL_MACHINE, 0 },
};
/// (S-C1) the same rows with 3000 first: the child as 54 starts it when 7F6DB0 is true (6017E0: the default state 3000)
const SageFsm::StateDef ENTER54_WAIT_ROWS[] =
{
	ENTER54_ROWS[5], ENTER54_ROWS[0], ENTER54_ROWS[1], ENTER54_ROWS[2], ENTER54_ROWS[3], ENTER54_ROWS[4], ENTER54_ROWS[6],
};
const SageFsm::MachineDef ENTER54_MACHINE =
{
	"MoveToGoalAndEnterStateMachine", 0x803EC0, ENTER54_ROWS, (UnsignedShort)( sizeof(ENTER54_ROWS) / sizeof(ENTER54_ROWS[0]) )
};
const SageFsm::MachineDef ENTER54_WAIT_MACHINE =
{
	"MoveToGoalAndEnterStateMachine", 0x803EC0, ENTER54_WAIT_ROWS, (UnsignedShort)( sizeof(ENTER54_WAIT_ROWS) / sizeof(ENTER54_WAIT_ROWS[0]) )
};

/// (S-C1) 810BD0's 54 (root_callbacks.tsv: success 77, failure 0, no conditions; no AIStateType: param -1). Put into
/// UNIT_ROOT by buildEnter54Rows (its success 0 with CSE_RA3_GARRISON_OLD=1, as 15's)
const SageFsm::StateDef ENTER54_ROW =
{
	RA3States::MOVE_TO_GOAL_AND_ENTER, "UnitAIMoveToGoalAndEnterState", &makeMoveToGoalAndEnter, -1, RA3States::GARRISONED,
	ra3Of( AI_IDLE ), nullptr, 0, &ENTER54_MACHINE, 0
};

/// (7F23C0) the object's stance is this one (AIUpdateInterface::RA3Stance: the argument). (F1) Only once that stance's
/// idle root is a native state of the machine (F5); until then Idle stays (see RA3UnitIdleState). The rows with it are
/// root rows: the machine is a SageMachine
Bool stanceIs( State *state, Int stance )
{
	const SageMachine *machine = static_cast<const SageMachine *>( state->getMachine() );
	const StateID root = machine->rootForStance( stance );
	if ( root == INVALID_STATE_ID || !machine->isNative( root ) )
		return false;
	// (round 24 B, 2026-11-08) not while the object is being created: it has no place yet (AIUpdateInterface::
	// ra3MachineCreating); Idle goes on at its first update
	if ( RA3AIUpdateInterface::ra3MachineCreating() )
		return false;
	const AIUpdateInterface *ai = state->getMachineOwner()->getAI();
	if ( aircraftOnGround( state ) )
		return false;
	return ai && RA3AIUpdateInterface::fromAI(ai)->ra3StancesApply() && RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == stance &&
		RA3StancesBehavior::hasStance( state->getMachineOwner() );
}

/// Idle's conditions, in the original's order (mode 7, 810BD0: the stance of argument 1 first)
const SageFsm::CondDef IDLE_CONDS[] =
{
	{ &stanceIs, RA3States::AGGRESSIVE,  RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE,    "stance AGGRESSIVE" },
	{ &stanceIs, RA3States::GUARD,       RA3AIUpdateInterface::RA3_STANCE_GUARD,         "stance GUARD" },
	{ &stanceIs, RA3States::HOLD_GROUND, RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION, "stance HOLD_POSITION" },
	{ &stanceIs, RA3States::HOLD_FIRE,   RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE,     "stance HOLD_FIRE" },
};

/// what game commands start (SageMachine::enterGameState): their roots are not states of the machine yet (F8 / F9; F7: 96
/// is, in modes 7 / 3 and the aircraft's, unless CSE_RA3_SPECIALPOWER96_OLD=1)
const SageFsm::CommandDef COMMANDS[] =
{
	{ SageFsm::CMD_SPECIAL_POWER, RA3States::DO_SPECIAL_POWER },
	{ SageFsm::CMD_GARRISON,      RA3States::GARRISONED },
	{ SageFsm::CMD_PARACHUTE,     RA3States::PARACHUTE_TO_GROUND },
};

//-------------------------------------------------------------------------------------------------
// The aircraft's roots and machines (80EE50, 80F710, 810A10, 810B20, 812610, 812990, 81E420, 81E720, 8274F0, 811FC0, 812120, 8123D0, 8124E0, 81E180, 8118F0,
// 804220, 811530, 8116E0, 812850: rows, conditions and the timed states' frames, E1). What a state does in the air is RA3JetAIUpdate's: 1002 and 1010
// (8006A0, 81EB30), 1013 (8004B0), 1014 (8005C0), the pads and the queue at the airfield (763790, 74C5F0).
//   54's machine (812C30) goes by KindOf 72 PRODUCED_AT_HELIPAD: 812610, else 812990. The kind is the data's (SageObjectImport, madeAtHelipad)
//   CSE_RA3_AIRCRAFT_S1_MODE_OLD=1: by the machine's mode; CSE_RA3_AIRCRAFT_LANDING_PAD=1: by a pad kept
//   The helicopters' 1013 -> 1010 -> 1014 -> 1011 in the root itself: nothing in 1.12 enters them by number, nor here (CSE_RA3_HELI_PADLAND_OLD=1:
//   after 54's 812610). 1001 UnitAITaxiFromHangerState (81EEE0) of 80EE50, and 1007: no code of 1.12 has the number for it (E2): 1001 is not here
//-------------------------------------------------------------------------------------------------

/// 7FDE80 (E1): the owner's status of that number (93 IS_LEAVING_FACTORY, 171 CLEARED_FOR_LANDING). With CSE_RA3_LANDING_QUEUE_OLD=1 nothing sets 171: there
/// it is a pad kept at its airfield
Bool ownerStatusBit( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	if ( RA3WeaponStatuses::isOn( obj, arg ) )
		return true;
	if ( RA3JetAIUpdate::ra3LandingQueueOn() )
		return false;
	static const Int cleared = ra3Status( "CLEARED_FOR_LANDING" );
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( obj->getAI( ) );
	return arg == cleared && jet != nullptr && jet->ra3HasPad();
}

/// 80DDD0 (E1): one of its weapons (79A940) is not full: 1011 -> 1014. 6DECF0: the rounds in the clip over its size; one without a clip is full
Bool weaponNotFull( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const Weapon *w = obj->getWeaponInWeaponSlot( (WeaponSlotType)i );
		if ( w == nullptr || w->getClipSize() <= 0 )
			continue;
		// (rules 4, E253 12-14, BIRTH_RELOAD_ALL: 80DDD0's 6DECF0 reads +0x1C, full while it reloads (7BDF60), R51A-8 / R51A-10, E2 + E3: a new
		// plane in 1011 from the next frame, its weapons reloading) the clip's rounds (Weapon::ra3ReadsClipRounds); =1: as before
		if ( RA3Weapon::ra3ReadsClipRounds( obj ) ? (Int)RA3Weapon::orNone(w).ra3ClipRounds() < w->getClipSize()
			 : ( (Int)w->getRemainingAmmo() < w->getClipSize() || w->getStatus() == RELOADING_CLIP ) )
			return true;
	}
	return false;
}

/// 7F2540 (E1): it has weapons, and each of them (7251E0, 712E90) has an empty clip and a reload type other than AUTO -> 54.
/// CSE_RA3_AIRCRAFT_RELOAD_OLD=1: Zero Hour's question alone (isOutOfSpecialReloadAmmo); CSE_RA3_RELOAD_7251_OLD=1: that one first, then this
Bool aircraftReloadOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_RELOAD_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_RELOAD_OLD")[0] == '1';
	return old;
}
Bool reload7251Old()
{
	return !RA3Pathfinder::ra3Rules4Game() ||
		( CSE_LOGIC_ENV("CSE_RA3_RELOAD_7251_OLD") && CSE_LOGIC_ENV("CSE_RA3_RELOAD_7251_OLD")[0] == '1' );
}
Bool weaponNeedsReload( State *state, Int arg )
{
	const Object *obj = state->getMachineOwner();
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( obj->getAI( ) );
	// (rules 4, T38-12) 7251E0 alone (reload7251Old); CSE_RA3_AIRCRAFT_RELOAD_OLD=1: Generals' gate alone, as before
	const Bool only7251 = !aircraftReloadOld() && !reload7251Old();
	if ( jet == nullptr || ( only7251 ? !obj->hasAnyWeapon() : !jet->isOutOfSpecialReloadAmmo() ) )
		return false;
	if ( aircraftReloadOld() )
		return true;
	for ( Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i )
	{
		const Weapon *weapon = obj->getWeaponInWeaponSlot( (WeaponSlotType)i );
		// (rules 4, E253 12-14, BIRTH_RELOAD_ALL: 7251E0 reads the clip's +28, full while it reloads, E2) the clip's rounds: a new plane
		// reloading does not go home (WP17's reason gone); =1: as before
		if ( weapon != nullptr && ( ( RA3Weapon::ra3ReadsClipRounds( obj ) ? RA3Weapon::orNone(weapon).ra3ClipRounds() : weapon->getRemainingAmmo() ) != 0 ||
			 weapon->getTemplate()->getReloadType() == AUTO_RELOAD ) )
			return false;
	}
	return true;
}

/// 7F2570 (E1): the airfield it goes to is gone, or does not take it any more (755010) -> 1, of the root's 54
Bool goalLost( State *state, Int arg )
{
	const Object *goal = state->getMachineGoalObject();
	if ( goal == nullptr || goal->isEffectivelyDead() )
		return true;
	// (755010, E1) the airfield it goes to does not take it any more: sold, disabled, not its side's. CSE_RA3_JET_AIRFIELD_OLD=1: dead only
	return RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_JET_AIRFIELD_OLD") ) && !RA3JetAIUpdate::ra3FieldTakes( goal, state->getMachineOwner() );
}

/// 80DD30 (812120's and 8124E0's 1 -> 2000, E1): within 0.75 of its locomotor's AttackPathTrailDistance (+324) of the target, level: status 157
/// RESET_GOAL_POSITION on, true. CSE_RA3_AIRCRAFT_STRAFE_OLD=1: never
Bool aircraftStrafeOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_STRAFE_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_STRAFE_OLD")[0] == '1';
	return old;
}
Bool tooCloseToStrafe( State *state, Int arg )
{
	if ( aircraftStrafeOld() )
		return false;
	Object *obj = state->getMachineOwner();
	const Object *goal = goalOf( state );
	const AIUpdateInterface *ai = obj->getAI();
	const RA3Locomotor *loco = ai ? RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() : nullptr;
	if ( goal == nullptr || loco == nullptr )
		return false;
	const Real dx = obj->getPosition()->x - goal->getPosition()->x;
	const Real dy = obj->getPosition()->y - goal->getPosition()->y;
	const Real within = 0.75f * loco->getRA3AttackPathTrailDistance();
	if ( within * within < dx * dx + dy * dy )
		return false;
	RA3WeaponStatuses::set( obj, "RESET_GOAL_POSITION", TRUE );
	return true;
}

/// (F10) 81C560 (8274F0's 1 -> 92, E1 round 21 A 13: the point in the weapon set's reach): not 81C5E0
Bool attackPositionInRange( State *state, Int arg ) { return !attackPositionOutOfRange( state, arg ); }

/// (F10) the root machine of a state's owner (a child machine's states: the AI's; the root's own while it is built)
StateMachine *rootMachineOf( StateMachine *machine )
{
	if ( dynamic_cast<AIStateMachine *>( machine ) )
		return machine;
	AIUpdateInterface *ai = machine->getOwner()->getAI();
	return ai ? ai->getRootStateMachine() : machine;
}

/// (F10) a state played by one of RA3JetAIUpdate's (Generals') own (HeliAIStateMachine's), inside, on the root machine (as
/// 86's AIMoveOutOfTheWayState): param the JetAIStateType (RA3JetAIUpdate::RA3JetState), | HOST_UNLESS_AIRBORNE: done at once
/// when the owner is in the air (S9). Without a RA3JetAIUpdate: done at once. The neutral jet rows: the same, at the root.
/// | HOST_T16: Red Alert 3's own one if RA3JetAIUpdate has it for that state (ra3MakeT16State: take-off, turn over the pad,
/// landing, after the original's test16-5,6), unless its _OLD switch is on
/// CustomSageEngine (rules 4, result-A package 3 E) CSE_RA3_LAND_NOACQ_OLD=1: not (RA3HostedJetState: no statuses 25 / 207)
static Bool landNoAcqOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !( CSE_LOGIC_ENV("CSE_RA3_LAND_NOACQ_OLD") && CSE_LOGIC_ENV("CSE_RA3_LAND_NOACQ_OLD")[0] == '1' );
}
/// | HOST_AT_POINT: 1010 at the machine's own point (81EB30 with +60 off), on the machine the state is in
enum { HOST_UNLESS_AIRBORNE = 0x10000, HOST_T16 = 0x20000, HOST_AT_POINT = 0x40000 };
class RA3HostedJetState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HostedJetState, "RA3HostedJetState" )
public:
	RA3HostedJetState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_inner( nullptr ), m_on( FALSE )
	{
		if ( RA3JetAIUpdate::fromAI( machine->getOwner( )->getAI() ) )
		{
			if ( def.param & HOST_AT_POINT )
				m_inner = RA3JetAIUpdate::ra3MakeLandAtPoint( machine );
			else if ( def.param & HOST_T16 )
				m_inner = RA3JetAIUpdate::ra3MakeT16State( rootMachineOf( machine ), def.param & 0xFFFF );
			if ( m_inner == nullptr )
				m_inner = RA3JetAIUpdate::ra3MakeGeneralsState( rootMachineOf( machine ), def.param & 0xFFFF );
		}
	}
	virtual StateReturnType onEnter() override
	{
		m_on = FALSE;
		// CustomSageEngine (rules 4, result-A package 3 E; R40A-7 / R41B-9: masks41, E2) Red Alert 3's statuses by these states' callbacks:
		// 1010 UnitAILandState's enter (800350 through 81EB30) puts 25 NO_AUTO_ACQUIRE and 207 LANDING_IN_PROGRESS on; 1002
		// UnitAITakeOffState's enter (8006A0) clears 207 (and 149, below), its exit (812C80) 25; 1013's exit
		// and 1014's enter and exit (800540 / 8005C0 / 800640) clear 207 too. 25 stops the target scan (ra3ScanMayRun).
		// CSE_RA3_LAND_NOACQ_OLD=1: none, as before. (8004B0, 812800 -> 8009F0, E1) 1013's enter puts 207 on, but for one of the KindOf
		// PRODUCED_AT_HELIPAD, and 1010's exit takes it off: CSE_RA3_LANDING_STATUS_OLD=1: neither
		if ( landNoAcqOn() )
		{
			const Int which = getDef().param & 0xFFFF;
			if ( which == RA3JetAIUpdate::RA3_JET_LANDING )
			{
				RA3WeaponStatuses::set( getMachineOwner(), "NO_AUTO_ACQUIRE", TRUE );
				RA3WeaponStatuses::set( getMachineOwner(), "LANDING_IN_PROGRESS", TRUE );
			}
			else if ( which == RA3JetAIUpdate::RA3_JET_TAKING_OFF || which == RA3JetAIUpdate::RA3_JET_RELOAD_AMMO )
				RA3WeaponStatuses::set( getMachineOwner(), "LANDING_IN_PROGRESS", FALSE );
			else if ( which == RA3JetAIUpdate::RA3_JET_ORIENT_FOR_PARKING_PLACE && !getMachineOwner()->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) &&
				stateOf112( CSE_LOGIC_ENV("CSE_RA3_LANDING_STATUS_OLD") ) )
				RA3WeaponStatuses::set( getMachineOwner(), "LANDING_IN_PROGRESS", TRUE );
		}
		// (S9; round 24 B A1, 8006A0) in the air: its FLYING (RA3JetAIUpdate::ra3Flying: 1002 sets it when done, 1010 clears
		// it as it begins), not its height
		RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( getMachineOwner( )->getAI() );
		const Bool airMoverOld = CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD")[0] == '1';
		const Bool skipTransformerTakeoff = !airMoverOld && RA3Pathfinder::ra3Rules4Game() && !getMachineOwner()->isKindOf( KINDOF_AIRCRAFT ) &&
			!RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_FLYING_1002_OLD") );
		if ( m_inner == nullptr || ( ( getDef().param & HOST_UNLESS_AIRBORNE ) && jet != nullptr && ( jet->ra3Flying() || skipTransformerTakeoff ) ) )
		{
			if ( skipTransformerTakeoff && jet != nullptr )
				jet->ra3SetFlying( TRUE );
			return STATE_SUCCESS;
		}
		if ( jet != nullptr && ( getDef().param & 0xFFFF ) == RA3JetAIUpdate::RA3_JET_LANDING )
			jet->ra3SetFlying( FALSE );	// (800350)
		if ( ( getDef().param & 0xFFFF ) == RA3JetAIUpdate::RA3_JET_TAKING_OFF && stateOf112( nullptr ) )
			RA3WeaponStatuses::set( getMachineOwner(), "IS_MOVING_TO_RALLY_POINT", FALSE );	// (8006A0)
		m_on = TRUE;
		return noteFlying( m_inner->onEnter() );
	}
	virtual StateReturnType update() override { return m_on ? noteFlying( m_inner->update() ) : STATE_SUCCESS; }
	/// (round 24 B A1, 8006A0 / 7F3980) a take-off done: FLYING
	StateReturnType noteFlying( StateReturnType result )
	{
		if ( result == STATE_SUCCESS && ( getDef().param & 0xFFFF ) == RA3JetAIUpdate::RA3_JET_TAKING_OFF )
			if ( RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( getMachineOwner( )->getAI() ) )
				jet->ra3SetFlying( TRUE );
		// (rules 4, S-E2b = SM-13 W-3d; r28 C, E1: 8007F0 -> 7F3980 -> AI vt+608: the explicit point at the take-off's top,
		// kept by 812C80 / 8009F0, r34 E R34-46 (6)) on the winged mover (RA3Mover::wingsOn: rules 4) it hovers there after
		// the take-off until its next path (RA3JetAIUpdate::ra3Hover). CSE_RA3_W_HOVER_OLD=1: not (the hold circle at once)
		if ( result == STATE_SUCCESS && ( getDef().param & 0xFFFF ) == RA3JetAIUpdate::RA3_JET_TAKING_OFF &&
		     !( CSE_LOGIC_ENV("CSE_RA3_W_HOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_W_HOVER_OLD")[0] == '1' ) )
			if ( RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( getMachineOwner( )->getAI() ) )
				if ( RA3Mover::wingsOn( getMachineOwner() ) )
					jet->ra3SetHover( TRUE, getMachineOwner()->getPosition() );
		// CustomSageEngine (rules 4, E181 12-06, the aircraft move package; CSE_RA3_HOVER_FLY_MOVER_OLD; t47q-a 983 f1763-1786, E3: its take-off's
		// direct steps braked to half at the top, its first path step from 7.5) a HOVER flier's next path on the mover starts at its
		// brake step (only where the take-off is not the mover's own: RA3JetAIUpdate::ra3VerticalByMover)
		if ( result == STATE_SUCCESS && ( getDef().param & 0xFFFF ) == RA3JetAIUpdate::RA3_JET_TAKING_OFF && !RA3JetAIUpdate::ra3VerticalByMover() )
		{
			Object *owner = getMachineOwner();
			AIUpdateInterface *ai = owner->getAI();
			RA3Locomotor *loco = ai != nullptr ? RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() : nullptr;
			if ( loco != nullptr && RA3Mover::hoverFlyOn( owner, loco ) )
				RA3AIUpdateInterface::fromAI(ai)->ra3MoverForHold()->ra3CarrySpeed( loco->ra3BrakePerStep( owner ) );
		}
		return result;
	}
	virtual void onExit( StateExitType status ) override
	{
		if ( m_on )
			m_inner->onExit( status );
		m_on = FALSE;
		// (rules 4, result-A package 3 E) 1002's exit (812C80) clears 25; 1013's / 1014's (800540 / 800640) 207
		if ( landNoAcqOn() )
		{
			const Int which = getDef().param & 0xFFFF;
			if ( which == RA3JetAIUpdate::RA3_JET_TAKING_OFF )
				RA3WeaponStatuses::set( getMachineOwner(), "NO_AUTO_ACQUIRE", FALSE );
			else if ( which == RA3JetAIUpdate::RA3_JET_ORIENT_FOR_PARKING_PLACE || which == RA3JetAIUpdate::RA3_JET_RELOAD_AMMO ||
				( which == RA3JetAIUpdate::RA3_JET_LANDING && stateOf112( CSE_LOGIC_ENV("CSE_RA3_LANDING_STATUS_OLD") ) ) )
				RA3WeaponStatuses::set( getMachineOwner(), "LANDING_IN_PROGRESS", FALSE );
		}
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	/** Xfer Method
		* Version Info
		* 1: Initial version: on, the inner state
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferBool( &m_on );
		if ( m_inner )
			xfer->xferSnapshot( m_inner );
	}
	virtual void loadPostProcess() override { }
private:
	State *m_inner;
	Bool m_on;
};
RA3HostedJetState::~RA3HostedJetState() { if ( m_inner ) deleteInstance( m_inner ); }

State *makeHostedJet( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3HostedJetState)( machine, def ); }

/// (F10) a neutral jet row: RA3JetAIUpdate's state of that JetAIStateType (param), as HeliAIStateMachine has it; a gap
/// without a RA3JetAIUpdate (an aircraft mode at a plain AI module: none in the data)
State *makeJetNeutral( StateMachine *machine, const SageFsm::StateDef &def )
{
	State *s = RA3JetAIUpdate::fromAI( machine->getOwner( )->getAI() ) ? RA3JetAIUpdate::ra3MakeGeneralsState( machine, def.param ) : nullptr;
	return s ? s : SageFsm::makeGap( machine, def );
}

/// CustomSageEngine (rules 4, R38-11 (2); IDA round 38 B, E1 + E2: 7F38B0 = 54 UnitAIReturnForLandingState's cleanup (C54378's
/// 7th slot; r27 w27.c 18411-18453), whose 7F3904 calls the pad interface's vt+0x18 7632D0 releaseSpace; 74C5F0 takes it
/// out of the landing queue, rally36.c 1341-1372) 54's exit lets its pad go whatever the exit's type: status 171
/// CLEARED_FOR_LANDING off, out of the airfield's landing queue, releaseSpace. A parked aircraft (812990's 1011 is 54's
/// child) frees its pad with its next order, and one coming back takes the first free pad, its own or not (test21 R4,
/// E3: 1398 / 1401 swapped pads). KeepsParkingSpaceWhenAirborne still rules the take-off's release (1002's 812C80:
/// RA3AirVerticalState) as before. With CSE_RA3_LANDING_QUEUE_OLD=1: no landing queue (1020 grants on a pad kept: S2; 763790 / 74C5F0
/// not ported), so a waiting 1009 takes the first free pad itself (in the order of their updates, not of a queue: the
/// coordinator 11-23). (7F38B0 last takes off what its ReturnToProducerSpecialPower gave it: returnPowerOver.) Rules 4 unless
/// CSE_RA3_PAD_KEPT_OLD=1 (the pad kept while it flies, none taken in 1009: as before)
/// (rules 4, PD-2, air package 4; IDA round 39 B R39B-15, E1 + E2) that is replaced by the original's landing
/// queue (RA3JetAIUpdate::ra3LandingQueueOn: 1020 asks the airfield, 763790; 1009 only waits; the airfield clears the
/// queue's head, 7DEE00, or makes room, 7B1590; 54's exit takes it out, 74C5F0) unless CSE_RA3_LANDING_QUEUE_OLD=1
static Bool padKeptNew()
{
	return RA3Pathfinder::ra3Rules4Game() && !( CSE_LOGIC_ENV("CSE_RA3_PAD_KEPT_OLD") && CSE_LOGIC_ENV("CSE_RA3_PAD_KEPT_OLD")[0] == '1' );
}

/// 812990's 1020 UnitAIRequestClearanceState (vtable C501D8, E1: enter 7F3830, update 6018F0): the airfield is asked (739720 -> 763790): cleared -> 1019, or put
/// in its queue -> 1. CSE_RA3_LANDING_QUEUE_OLD=1: by a pad kept
class RA3RequestClearanceState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RequestClearanceState, "RA3RequestClearanceState" )
public:
	RA3RequestClearanceState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	/// (rules 4, PD-2; IDA round 39 B R39B-15, E1: 7F3830 -> 739720 -> 763790) with the landing queue on
	/// (RA3JetAIUpdate::ra3LandingQueueOn): the airfield clears it at once ((its queue empty and a pad free) or a pad already
	/// its: a pad reserved, status 171, the machine's point on the pad -> -1, 1019) or queues it (the machine's point the
	/// airfield's place +- QueueDistance in x and y, the logic's random integers -> -2: 1 there, then 1009). The machine's +124
	/// goes to 0 (7F3830): the pad and the place to wait at are as the airfield gave them. Else (or no airfield) as before (answer)
	virtual StateReturnType onEnter() override
	{
		if ( SageChildMachine *machine = pickAlways() ? dynamic_cast<SageChildMachine *>( getMachine() ) : nullptr )
			machine->setFlags( machine->getFlags() | CHILD_NO_PICK );
		if ( RA3JetAIUpdate::ra3LandingQueueOn() )
			if ( RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( getMachineOwner( )->getAI() ) )
			{
				Coord3D point;
				const Int cleared = jet->ra3RequestLanding( &point );
				if ( cleared >= 0 )
				{
					getMachine()->setGoalPosition( &point );
					return cleared ? STATE_SUCCESS : STATE_FAILURE;
				}
			}
		return answer();
	}
	virtual StateReturnType update() override { return answer(); }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
private:
	StateReturnType answer()
	{
		const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( getMachineOwner( )->getAI() );
		return jet && jet->ra3HasPad() ? STATE_SUCCESS : STATE_FAILURE;
	}
};
RA3RequestClearanceState::~RA3RequestClearanceState() { }

/// (E2: the states' +36) what waits for its clearance (C54458: 7A8B70) and what is parked (C542A8: the same) is idle, and 54 as its child's state is
/// (C54378: 7F10A0): an order that waits behind its way home by an ability begins while it still circles (81D5E0). CSE_RA3_LANDING_IDLE_OLD=1: only once it is parked
static Bool landingIsIdle() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_LANDING_IDLE_OLD") ); }

/// 812990's 1009 UnitAIWaitForClearanceState (vtable C54458, E1: enter and update 7F3A40): done once it has status 171 CLEARED_FOR_LANDING
class RA3WaitForClearanceState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WaitForClearanceState, "RA3WaitForClearanceState" )
public:
	RA3WaitForClearanceState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return update(); }
	virtual StateReturnType update() override
	{
		// (rules 4, R38-11 (2), CSE_RA3_PAD_KEPT_OLD; without 763790's landing queue only) no pad
		// yet: the first free one now, if there is one (RA3JetAIUpdate::ra3TryPad); granted then (S2: a pad kept is 171)
		// (rules 4, PD-2: 7F3A40 only waits for 171, E1) with the landing queue on (RA3JetAIUpdate::ra3LandingQueueOn) the
		// airfield clears it (ParkingPlaceBehavior's update), it takes no pad itself
		if ( padKeptNew() && !RA3JetAIUpdate::ra3LandingQueueOn() )
		{
			if ( RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( getMachineOwner( )->getAI() ) )
				jet->ra3TryPad();
		}
		return ownerStatusBit( this, getDef().param ) ? STATE_SUCCESS : STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override { }
	virtual Bool isIdle() const override { return landingIsIdle() || SageState::isIdle(); }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3WaitForClearanceState::~RA3WaitForClearanceState() { }

/// 1011 UnitAIPArkedState (vtable C542A8, E1: enter 7F3730, update 8805C0, exit 7EDB60): its place claimed (6FB400), and there it stays till
/// 80DDD0 or an order. 7F3730 (727CF0): status PARKED_AT_AIRFIELD on, JETEXHAUST off, the drawing's sound off (528FB0); 7EDB60 (746AA0) the other
/// way round. RA3JetAIUpdate has the first two by where the aircraft is. CSE_RA3_JET_STEP_OLD=1: the sound by RA3JetAIUpdate::engineSound
class RA3ParkedState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ParkedState, "RA3ParkedState" )
public:
	RA3ParkedState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( RA3JetAIUpdate *jet = RA3JetAIUpdate::of( getMachineOwner() ) )
			jet->ra3EngineHeard( FALSE );
		claimPlace( getMachineOwner() );
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override { return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override
	{
		if ( RA3JetAIUpdate *jet = RA3JetAIUpdate::of( getMachineOwner() ) )
			jet->ra3EngineHeard( TRUE );
	}
	virtual Bool isIdle() const override { return landingIsIdle() || SageState::isIdle(); }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override { xferNoData( xfer, rootMachineOf( getMachine() ), &readOldIdle ); }
	virtual void loadPostProcess() override { }
};
RA3ParkedState::~RA3ParkedState() { }

/// CustomSageEngine (rules 4, A2; IDA round 38 B R38-07 (b), E2: capstone 7FFE20-800088, the whole function, straight code; not an
/// IDA function, so no pseudocode: E1 wants round 39's rescue; as r34 B R34-18) 812120 / 8124E0's 2000
/// UnitAIGetStrafePositionState (C50100), its enter 7FFE20: s = 600B10(the current locomotor template's +0x148, +0x14C)
/// (AttackPathTrailDistanceMinScale / MaxScale: a logic random value between them; none drawn when MaxScale - MinScale
/// <= 0: MaxScale), dist = s x +0x144 (AttackPathTrailDistance); A = the owner's heading (7E2920: cos, sin, 0), B = the
/// target's (the machine's goal object, 6112F0: goalOf), T = the target's position. A . B < -0.7 ([C5711C]; head on):
/// P = T + dist x (B.y, -B.x, 0), on the target's right; else P = T + dist x the unit vector from the owner to T (3D;
/// none when they are at one place): past the target. P's z as it comes (not on the ground). The machine's point P with
/// no angle (Goal_setPoint(.., FLT_MAX)), the goal object kept; success (-> 2001, which flies there; then 1 again). The
/// random value is drawn first, each time 2000 is entered: in the data only AlliedAntiGroundAircraft's and
/// AlliedAttackDrone's locomotors have Min != Max (0.8 / 1.2), where the logic stream has one draw more, as the
/// original's. Only in a rules-4 game (RA3Pathfinder::ra3Rules4Game); CSE_RA3_STRAFE_POINT_OLD=1: as before
/// (RA3AirRunPointState: 300 on along its heading, on the ground)
Bool strafePointOld()
{
	return !RA3Pathfinder::ra3Rules4Game() ||
		( CSE_LOGIC_ENV("CSE_RA3_STRAFE_POINT_OLD") && CSE_LOGIC_ENV("CSE_RA3_STRAFE_POINT_OLD")[0] == '1' );
}
StateReturnType strafePointEnter( State *state )
{
	Object *obj = state->getMachineOwner();
	const Object *goal = goalOf( state );
	const AIUpdateInterface *ai = obj->getAI();
	const RA3Locomotor *loco = ai ? RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() : nullptr;
	const Real lo = loco ? loco->getRA3AttackPathTrailMinScale() : 1.0f;
	const Real hi = loco ? loco->getRA3AttackPathTrailMaxScale() : 1.0f;
	const Real s = hi - lo > 0.0f ? GameLogicRandomValueReal( lo, hi ) : hi;
	const Real dist = s * ( loco ? loco->getRA3AttackPathTrailDistance() : 0.0f );
	const Real ax = DETMATH_cosf( obj->getOrientation() ), ay = DETMATH_sinf( obj->getOrientation() );
	const Real bx = DETMATH_cosf( goal->getOrientation() ), by = DETMATH_sinf( goal->getOrientation() );
	const Coord3D *t = goal->getPosition();
	Coord3D at = *t;
	if ( ax * bx + ay * by < -0.7f )
	{
		at.x += dist * by;
		at.y -= dist * bx;
	}
	else
	{
		const Coord3D *p = obj->getPosition();
		const Real dx = t->x - p->x, dy = t->y - p->y, dz = t->z - p->z;
		const Real len2 = dx * dx + dy * dy + dz * dz;
		if ( len2 > 0.0f )
		{
			const Real k = dist / sqrtf( len2 );
			at.x += dx * k;
			at.y += dy * k;
			at.z += dz * k;
		}
	}
	if ( SageChildMachine *child = dynamic_cast<SageChildMachine *>( state->getMachine() ) )
		child->setGoalPoint( &at, FLT_MAX );
	else
		state->getMachine()->setGoalPosition( &at );
	return STATE_SUCCESS;
}

/// 8118F0's 2000 UnitAICheckFarEnoughState (C4FF28: 7F33D0), 7FFC40's 85 UnitAIGetInitialRunPositionState (C50010: 7FF840), 7FFA40's 85
/// UnitAIGetFollowThroughPositionState (C4FF98: 7FF5F0) and 812120's / 8124E0's 2000 UnitAIGetStrafePositionState (C50100: 7FFE20, strafePointEnter). The first
/// three are the dive bomber's (mode 15), which neither game's data has. AIR_RUN_DISTANCE and AIR_FOLLOW_THROUGH: CSE_RA3_RUN_POINT_OLD=1 and
/// CSE_RA3_STRAFE_POINT_OLD=1 only
enum { RUN_FAR_ENOUGH = 0, RUN_INITIAL, RUN_FOLLOW_THROUGH, RUN_STRAFE };
const Real AIR_RUN_DISTANCE = 300.0f;
const Real AIR_FOLLOW_THROUGH = 100.0f;
class RA3AirRunPointState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AirRunPointState, "RA3AirRunPointState" )
public:
	RA3AirRunPointState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	/// (7F33D0, 7FF840, 7FF5F0, E1) by its locomotor's AttackPathStartRunDistance: far enough from the point or not; that far from the point on its own
	/// side of it; that far on the way it flies, or, if that is off the map, towards its middle (half its size, wherever it begins: the original's error)
	StateReturnType runPoint112()
	{
		const Object *obj = getMachineOwner();
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
		if ( loco == nullptr )
			return STATE_FAILURE;
		if ( getDef().param == RUN_STRAFE )		// (no target: 80DB20 ends the attack before 80DD30 sends it here)
			return STATE_FAILURE;
		const Real run = loco->getLocomotorTemplate()->getRA3AttackPathStartRunDistance();
		const Coord3D here = *obj->getPosition(), *point = getMachineGoalPosition(), *facing = obj->getUnitDirectionVector2D();
		if ( getDef().param == RUN_FAR_ENOUGH )
		{
			const Real dx = point->x - here.x, dy = point->y - here.y;
			return dx * dx + dy * dy > run * run ? STATE_SUCCESS : STATE_FAILURE;
		}
		const auto from = [run]( const Coord3D &place, const Coord3D &way ) -> Coord3D
		{
			const Real length = sqrtf( way.x * way.x + way.y * way.y + way.z * way.z ), part = length > 0.0f ? run / length : 0.0f;
			Coord3D to;
			to.set( place.x + way.x * part, place.y + way.y * part, place.z + way.z * part );
			return to;
		};
		Coord3D way, at;
		way.set( facing->x, facing->y, 0.0f );
		if ( getDef().param == RUN_INITIAL )
		{
			Coord3D back;
			back.set( here.x - point->x, here.y - point->y, here.z - point->z );
			at = from( *point, back.x * back.x + back.y * back.y + back.z * back.z >= 0.0001f ? back : way );
		}
		else
		{
			at = from( here, way );
			Region3D map;
			TheTerrainLogic->getExtent( &map );
			if ( at.x <= map.lo.x || at.x >= map.hi.x || at.y <= map.lo.y || at.y >= map.hi.y )
			{
				way.set( ( map.hi.x - map.lo.x ) * 0.5f - here.x, ( map.hi.y - map.lo.y ) * 0.5f - here.y, 0.0f );
				at = from( here, way );
			}
		}
		getMachine()->setGoalObject( nullptr );
		if ( SageChildMachine *child = dynamic_cast<SageChildMachine *>( getMachine() ) )
			child->setGoalPoint( &at, FLT_MAX );
		else
			getMachine()->setGoalPosition( &at );
		return STATE_SUCCESS;
	}
	virtual StateReturnType onEnter() override
	{
		if ( ( getDef().param != RUN_STRAFE || ( !strafePointOld() && goalOf( this ) == nullptr ) ) && stateOf112( CSE_LOGIC_ENV("CSE_RA3_RUN_POINT_OLD") ) )		// (=1: 300 and 100, as before)
			return runPoint112();
		const Object *obj = getMachineOwner();
		const Object *goal = getMachineGoalObject();
		const Coord3D t = goal ? *goal->getPosition() : *getMachineGoalPosition();
		const Coord3D *p = obj->getPosition();
		Real dx = t.x - p->x, dy = t.y - p->y;
		const Real d = sqrtf( dx * dx + dy * dy );
		if ( getDef().param == RUN_FAR_ENOUGH )
			return d >= AIR_RUN_DISTANCE ? STATE_SUCCESS : STATE_FAILURE;
		// CustomSageEngine (rules 4, A2) 2000 UnitAIGetStrafePositionState: 7FFE20's point (strafePointEnter; its target: goalOf)
		if ( getDef().param == RUN_STRAFE && !strafePointOld() && goalOf( this ) != nullptr )
			return strafePointEnter( this );
		if ( d > 0.01f )
		{
			dx /= d;
			dy /= d;
		}
		else
		{
			dx = DETMATH_cosf( obj->getOrientation() );
			dy = DETMATH_sinf( obj->getOrientation() );
		}
		Coord3D at = t;
		if ( getDef().param == RUN_INITIAL )
		{
			at.x -= dx * AIR_RUN_DISTANCE;
			at.y -= dy * AIR_RUN_DISTANCE;
		}
		else if ( getDef().param == RUN_FOLLOW_THROUGH )
		{
			at.x += dx * AIR_FOLLOW_THROUGH;
			at.y += dy * AIR_FOLLOW_THROUGH;
		}
		else
		{
			at.x += DETMATH_cosf( obj->getOrientation() ) * AIR_RUN_DISTANCE;
			at.y += DETMATH_sinf( obj->getOrientation() ) * AIR_RUN_DISTANCE;
		}
		at.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
		if ( getDef().param != RUN_STRAFE )
			getMachine()->setGoalObject( nullptr );
		getMachine()->setGoalPosition( &at );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3AirRunPointState::~RA3AirRunPointState() { }

State *makeRequestClearance( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3RequestClearanceState)( machine, def ); }
State *makeWaitForClearance( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3WaitForClearanceState)( machine, def ); }
/// CSE_RA3_PARKED_STATE_OLD=1: Zero Hour's idle inside 1011, as before
State *makeParked( StateMachine *machine, const SageFsm::StateDef &def )
{
	if ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_PARKED_STATE_OLD") ) )
		return newInstance(RA3ParkedState)( machine, def );
	return newInstance(RA3ParkedOldState)( machine, def );
}
State *makeAirRunPoint( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3AirRunPointState)( machine, def ); }

const StateID AIR_SUCCESS = (StateID)EXIT_MACHINE_WITH_SUCCESS;
const StateID AIR_FAILURE = (StateID)EXIT_MACHINE_WITH_FAILURE;
const Int TAKE_OFF = RA3JetAIUpdate::RA3_JET_TAKING_OFF | HOST_UNLESS_AIRBORNE | HOST_T16;
/// (test16) 1013 / 1010 with Red Alert 3's own turn over the pad and landing (ra3MakeT16State)
const Int PARK_ORIENT = RA3JetAIUpdate::RA3_JET_ORIENT_FOR_PARKING_PLACE | HOST_T16;
const Int LAND = RA3JetAIUpdate::RA3_JET_LANDING | HOST_T16;

/// (F10) 812610 JetMoveToGoalStateMachine (round 20 / 22, E1: the helicopters' 54, the aircraft's 1 and 86): 1002 take
/// off (S9), 104 skip, 83, 85 the path, 86 on it (7FDA00 -> 83); no 37 (a plane does not turn on the spot)
const SageFsm::CondDef JET_MOVE_TO_GOAL_CONDS[] = { { &noPath, 83, 0, "no path" } };
const SageFsm::StateDef JET_MOVE_TO_GOAL_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",          &makeHostedJet,        TAKE_OFF, 104, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 104,  "UnitAIAttemptSkipMoveState",  &makeAttemptSkipMove,  0, AIR_SUCCESS, 83, nullptr, 0, nullptr, 0 },
	{ 83,   "UnitAIStartMoveState",        &makeStartMove,        0, 85, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 85,   "UnitAICreatePathState",       &makeCreatePath,       0, 86, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 86,   "UnitAIMoveOnPathState",       &makeMoveToGoalOnPath, 0, AIR_SUCCESS, AIR_FAILURE, JET_MOVE_TO_GOAL_CONDS, 1, nullptr, 0 },
};
const SageFsm::MachineDef JET_MOVE_TO_GOAL_MACHINE =
{
	"JetMoveToGoalStateMachine", 0x812610, JET_MOVE_TO_GOAL_ROWS,
	(UnsignedShort)( sizeof(JET_MOVE_TO_GOAL_ROWS) / sizeof(JET_MOVE_TO_GOAL_ROWS[0]) )
};

//-------------------------------------------------------------------------------------------------
// The way to the pad and the transport helicopter's own states, 1.12's (E1):
//  1019 JetAILandingApproachState (C54158: enter 800260, update 7F49B0, cleanup 7F73C0): on its pad already (6E3C90: within 1.0 of
//    it): done; else its child 800180 (1 JetAIMoveToGoalState -> 9998 / 9999) to the pad (762F20, with the ParkingOffset), the point
//    as it is (+124 off), no angle; a winged one brakes there (Loc64 0x10 off: RA3Mover's wingsAirNoEndBrake).
//    CSE_RA3_LANDING_APPROACH1019_OLD=1: Zero Hour's internal move to it
//  28 UnitAIHeliEvacuateState (C53EB0: enter 7F3230, the helicopters' roots 80EE50 / 810B20 / 81DE50, 0 / 0): the root's point, where the
//    widest of those inside finds room (6CFAF0); in water as high as the point: failure; the child 811530: 2000 UnitAILandState at the
//    point -> 108 UnitAIAIEvacuateState (7EEB10: all out, done at once) -> 1002 up again. CSE_RA3_HELI_EVACUATE28_OLD=1: none of it,
//    our RA3LandHereState (3014) as before
//  68 UnitAIHeliPrepareForBoardingState (C53F20: enter 7F72E0, cleanup 7F3380, mode 13's root 810B20, -> 2000 / 0): status 41
//    TRANSPORT_MOVING_TO_CONTAIN while it lasts; the child 8116E0 with the passenger as its goal: 3000 UnitAIGetBoardingLocationState
//    (7F3120: its own place if the passenger can get there, made to fit the passenger, else the passenger's) -> 3001 there (812610: 1002
//    first) -> 3002 UnitAILandState -> 3004 UnitAIAdjustLandedTransportHeightState (811B00 / 8275B0 / 7FFD60: down at 81EA70's height, till
//    nobody wants in). 3001 and 3004: 7F24B0 (nobody wants in) -> 9998. The cleanup: nobody is waited for any more. Then 2000
//    UnitAITakeOffState, 0. (3003 UnitAIIdleState of 8116E0: no row leads to it.) Who calls it: RA3JetAIUpdate::ra3CallTransport.
//    CSE_RA3_HELI_BOARD68_OLD=1: none of it, RA3LandHereState when idle, as before
//-------------------------------------------------------------------------------------------------
enum { HELI_EVACUATE = 1, HELI_ALL_OUT, HELI_BOARD, HELI_BOARD_POINT, HELI_BOARD_HOLD };
class RA3AirLandingState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AirLandingState, "RA3AirLandingState" )
public:
	RA3AirLandingState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { m_at.zero(); m_aim.zero(); }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( obj->getAI() );
		if ( jet == nullptr )
			return STATE_FAILURE;
		m_aim = *getMachineGoalPosition();
		switch ( getDef().param )
		{
			case HELI_EVACUATE:
				return evacuationPoint( obj ) ? enterChild() : STATE_FAILURE;
			case HELI_BOARD:
				RA3WeaponStatuses::set( obj, "TRANSPORT_MOVING_TO_CONTAIN", TRUE );
				return enterChild();
			case HELI_BOARD_POINT:
				return boardingPoint( obj );
			case HELI_BOARD_HOLD:
			{
				// (811B00 -> 800350) as the landing's enter
				if ( landNoAcqOn() )
				{
					RA3WeaponStatuses::set( obj, "NO_AUTO_ACQUIRE", TRUE );
					RA3WeaponStatuses::set( obj, "LANDING_IN_PROGRESS", TRUE );
				}
				jet->friend_setAllowAirLoco( true );
				jet->chooseLocomotorSet( jet->friend_ra3DefaultLocomotorSet() );
				jet->ra3SetFlying( FALSE );
				obj->setModelConditionState( MODELCONDITION_LANDING );
				const Object *goal = getMachineGoalObject();
				jet->ignoreObstacleID( goal != nullptr ? goal->getID() : INVALID_ID );
				m_at = *obj->getPosition();
				m_aim = m_at;
				jet->ra3StepTo( m_at, m_aim );
				return STATE_CONTINUE;
			}
			case HELI_ALL_OUT:
				return STATE_CONTINUE;
			default:	// 1019
			{
				Coord3D pad;
				if ( !jet->ra3PadPosition( &pad ) )
					return STATE_FAILURE;
				const Coord3D *p = obj->getPosition();
				const Real dx = p->x - pad.x, dy = p->y - pad.y, dz = p->z - pad.z;
				if ( dx * dx + dy * dy + dz * dz <= 1.0f )
					return STATE_SUCCESS;
				m_aim = pad;
				return enterChild();
			}
		}
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( obj->getAI() );
		if ( jet == nullptr )
			return STATE_FAILURE;
		if ( getDef().param == HELI_ALL_OUT )
		{
			// (7EEB10 -> 751630: each is told to get out; 802450 takes each out as its state begins, E1: they are out before it leaves)
			ContainModuleInterface *contain = obj->getContain();
			if ( contain == nullptr )
				return STATE_FAILURE;
			contain->orderAllPassengersToExit( jet->getLastCommandSource(), !RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_EXIT_BELOW_OLD") ) );
			return STATE_SUCCESS;
		}
		if ( getDef().param == HELI_BOARD_HOLD )
		{
			if ( RA3JetAIUpdate::ra3VerticalByMover() )
				m_at = *obj->getPosition();
			// (8275B0) as high as who is waiting wants it now; not up again, but for a vehicle
			Coord3D there = *getMachineGoalPosition();
			Bool takesVehicle = FALSE;
			there.z = jet->ra3LandedHeight( there, &takesVehicle );
			if ( ( takesVehicle || there.z + 1.0f < m_at.z ) && fabs( m_at.z - there.z ) >= 1.0f )
				m_aim = there;
			jet->ra3StepTo( m_at, m_aim );
			return STATE_CONTINUE;
		}
		return updateChild();
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *obj = getMachineOwner();
		RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( obj->getAI() );
		if ( getDef().param == HELI_BOARD )
		{
			if ( RA3OpenContain *contain = dynamic_cast<RA3OpenContain *>( obj->getContain() ) )
			{
				// (734600 -> 4E8AA0 with 3, E1) those still on their way lose the orders kept for later; the one they carry out goes on
				std::vector<ObjectID> waiting;
				contain->getObjectsWantingToEnter( waiting );
				for ( ObjectID id : waiting )
					RA3OrderChain::drop( id );
				contain->forgetObjectsWanting();
			}
			RA3WeaponStatuses::set( obj, "TRANSPORT_MOVING_TO_CONTAIN", FALSE );
		}
		if ( getDef().param == HELI_BOARD_HOLD )
		{
			RA3WeaponStatuses::set( obj, "LANDING_IN_PROGRESS", FALSE );
			obj->clearModelConditionState( MODELCONDITION_LANDING );
			if ( jet != nullptr )
			{
				jet->ignoreObstacleID( INVALID_ID );
				if ( RA3Locomotor *loco = jet->getRA3CurLocomotor() )
					loco->setUsePreciseZPos( FALSE );
			}
		}
		releaseChild();
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		SageState::prepareChild( child );
		if ( getDef().param == HELI_BOARD )
			return;
		child->setGoalObject( nullptr );
		child->setGoalPoint( &m_aim, FLT_MAX );
		if ( getDef().param != HELI_EVACUATE )
			child->setFlags( child->getFlags() | CHILD_NO_PICK );
	}
	virtual void crc( Xfer *xfer ) override { }
	/** Xfer Method
		* Version Info
		* 1: Initial version: SageState's (the child), where it is put, where it goes
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		SageState::xfer( xfer );
		xfer->xferCoord3D( &m_at );
		xfer->xferCoord3D( &m_aim );
	}
private:
	/// 7F3230
	Bool evacuationPoint( const Object *obj )
	{
		const ContainModuleInterface *contain = obj->getContain();
		const ContainedItemsList *inside = contain != nullptr ? contain->getContainedItemsList() : nullptr;
		Object *widest = nullptr;
		if ( inside != nullptr )
			for ( Object *one : *inside )
				if ( one != nullptr && ( widest == nullptr ||
					one->getGeometryInfo().getBoundingCircleRadius() > widest->getGeometryInfo().getBoundingCircleRadius() ) )
					widest = one;
		fit( widest, m_aim );
		Real water = 0.0f;
		return !( TheTerrainLogic->isUnderwater( m_aim.x, m_aim.y, &water ) && water >= m_aim.z );
	}
	/// 7F3120
	/** (7F3120 -> 796D50 -> 6AF940, E1) by the zones, the structures in them. CSE_RA3_HELI_REACH_OLD=1: the question of the cells of 10,
		which nobody answers in a game without them: never, so it always went to its passenger */
	static Bool passengerReaches( const Object *passenger, const Coord3D &at )
	{
		const PathfindLocoProps &props = passenger->getAI()->getPathfindLocoProps();
		const char *old = CSE_LOGIC_ENV("CSE_RA3_HELI_REACH_OLD");
		if ( old != nullptr && old[0] == '1' )
			return TheAI->pathfinder()->clientSafeQuickDoesPathExist( props, passenger->getPosition(), &at );
		return RA3Pathfinder::get()->ra3QuickReach( "helicopter's boarding point", passenger, props, passenger->getPosition(), &at );
	}
	StateReturnType boardingPoint( const Object *obj )
	{
		Object *passenger = getMachineGoalObject();
		if ( passenger == nullptr || passenger->getAI() == nullptr )
			return STATE_FAILURE;
		Coord3D at = *obj->getPosition();
		if ( passengerReaches( passenger, at ) )
			fit( passenger, at );
		else
			at = *passenger->getPosition();
		if ( SageChildMachine *machine = dynamic_cast<SageChildMachine *>( getMachine() ) )
			machine->setGoalPoint( &at, FLT_MAX );
		return STATE_SUCCESS;
	}
	/// 6CFAF0: the place next to this one that has room for it
	static void fit( Object *one, Coord3D &at )
	{
		if ( one == nullptr || one->getAI() == nullptr )
			return;
		Coord3D place = at;
		if ( TheAI->pathfinder()->adjustDestination( one, one->getAI()->getPathfindLocoProps(), &place ) )
			at = place;
	}
	Coord3D m_at;	///< (3004) where it was put last
	Coord3D m_aim;	///< the child's point; (3004) where it goes
};
RA3AirLandingState::~RA3AirLandingState() { }

State *makeAirLanding( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3AirLandingState)( machine, def ); }
State *makeLandingApproach( StateMachine *machine, const SageFsm::StateDef &def )
{
	if ( RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_LANDING_APPROACH1019_OLD") ) )
		return makeAirLanding( machine, def );
	return makeHostedJet( machine, def );
}

/// 7F24B0: nobody wants in any more; then the repeated-command memory is forgotten (6D94B0)
Bool noBoarders( State *state, Int arg )
{
	Object *obj = state->getMachineOwner();
	const RA3OpenContain *contain = dynamic_cast<const RA3OpenContain *>( obj->getContain() );
	if ( contain != nullptr && contain->hasObjectsWantingToEnter() )
		return false;
	if ( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI( obj->getAI() ) )
		ai->ra3DupForgetB3();
	return true;
}

/// 800180
const SageFsm::StateDef LANDING_APPROACH_ROWS[] =
{
	{ 1, "JetAIMoveToGoalState", &makeMoveToGoal, 0, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, &JET_MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::MachineDef LANDING_APPROACH_MACHINE = { "JetLandingApproachStateMachine", 0x800180, LANDING_APPROACH_ROWS, 1 };

/// 811530 HeliEvacuateStateMachine
const Int LAND_AT_POINT = RA3JetAIUpdate::RA3_JET_LANDING | HOST_AT_POINT;
const SageFsm::StateDef HELI_EVACUATE_ROWS[] =
{
	{ 2000, "UnitAILandState",       &makeHostedJet,  LAND_AT_POINT, 108, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 108,  "UnitAIAIEvacuateState", &makeAirLanding, HELI_ALL_OUT, 1002, 1002, nullptr, 0, nullptr, 0 },
	{ 1002, "UnitAITakeOffState",    &makeHostedJet,  TAKE_OFF, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef HELI_EVACUATE_MACHINE = { "HeliEvacuateStateMachine", 0x811530, HELI_EVACUATE_ROWS, 3 };

/// 8116E0 HeliPrepareForBoardingStateMachine (CB1B5C, CB1B0C: 7F24B0 -> 9998)
const SageFsm::CondDef HELI_BOARD_CONDS[] = { { &noBoarders, AIR_SUCCESS, 0, "nobody wants in (7F24B0)" } };
const SageFsm::StateDef HELI_BOARD_ROWS[] =
{
	{ 3000, "UnitAIGetBoardingLocationState", &makeAirLanding, HELI_BOARD_POINT, 3001, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 3001, "JetAIMoveToGoalState",           &makeMoveToGoal, 0, 3002, AIR_FAILURE, HELI_BOARD_CONDS, 1, &JET_MOVE_TO_GOAL_MACHINE, 0 },
	{ 3002, "UnitAILandState",                &makeHostedJet,  LAND_AT_POINT, 3004, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 3004, "UnitAIAdjustLandedTransportHeightState", &makeAirLanding, HELI_BOARD_HOLD, AIR_SUCCESS, AIR_FAILURE, HELI_BOARD_CONDS, 1, nullptr, 0 },
};
const SageFsm::MachineDef HELI_BOARD_MACHINE = { "HeliPrepareForBoardingStateMachine", 0x8116E0, HELI_BOARD_ROWS, 4 };

/// the helicopters' root rows over ROOT's (buildAircraftRoots): 28 (80EE50), 68 and 2000 (810B20)
const SageFsm::StateDef HELI_EVACUATE_ROW =
	{ RA3States::MOVE_AND_EVACUATE, "UnitAIHeliEvacuateState", &makeAirLanding, HELI_EVACUATE, 0, 0, nullptr, 0, &HELI_EVACUATE_MACHINE, 0 };
const SageFsm::StateDef HELI_TRANSPORT_ROWS[] =
{
	{ RA3States::PREPARE_FOR_BOARDING, "UnitAIHeliPrepareForBoardingState", &makeAirLanding, HELI_BOARD, 2000, 0, nullptr, 0, &HELI_BOARD_MACHINE, 0 },
	{ 2000, "UnitAITakeOffState", &makeHostedJet, TAKE_OFF, 0, 0, nullptr, 0, nullptr, 0 },
};

/// (F10) 812990 ReturnForLandingStateMachine (r22 B, state_defs_r22.tsv + air22.c, E1; the hand rows): ask (1020), there
/// (1), wait (1009), the approach (1019: S2, Generals' JetOrHeliReturnForLandingState to the pad kept), the facing
/// (1013: test16, RA3AirHoverOrientState), down (1010: test16,
/// RA3AirVerticalState; HeliTakeoffOrLandingState with its _OLD), the reload (1014, JetOrHeliReloadAmmoState),
/// parked (1011; 80DDD0 -> 1014). The callbacks of 1019 / 1013 / 1010 / 1014 (800260, 8004B0 / 7F3800 / 800540, 81EB30 /
/// 800410 / 812800, 8005C0 / 7EDB90 / 800640) are those states' work. 1020's condition is never asked, in 1.12 either (E1): its enter 7F3830 gives
/// -1 or -2, and a state's conditions are asked only when it goes on (609B20 -> 6016A0 -> 601620)
const SageFsm::CondDef CLEARANCE_CONDS[] = { { &ownerStatusBit, 1011, 93, "status 93 IS_LEAVING_FACTORY (7FDE80)" } };
const SageFsm::CondDef LANDING_MOVE_CONDS[] = { { &ownerStatusBit, 1019, 171, "status 171 CLEARED_FOR_LANDING (7FDE80)" } };
const SageFsm::CondDef PARKED_CONDS[] = { { &weaponNotFull, 1014, 0, "a weapon not full (80DDD0)" } };
const SageFsm::StateDef RETURN_FOR_LANDING_ROWS[] =
{
	{ 1020, "UnitAIRequestClearanceState", &makeRequestClearance, 0, 1019, 1, CLEARANCE_CONDS, 1, nullptr, 0 },
	{ 1,    "JetAIMoveToGoalState",        &makeMoveToGoal,       0, 1009, AIR_FAILURE, LANDING_MOVE_CONDS, 1, &JET_MOVE_TO_GOAL_MACHINE, 0 },
	{ 1009, "UnitAIWaitForClearanceState", &makeWaitForClearance, 171, 1019, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1019, "JetAILandingApproachState",   &makeLandingApproach,  RA3JetAIUpdate::RA3_JET_RETURNING_FOR_LANDING, 1013, AIR_FAILURE,
		nullptr, 0, &LANDING_APPROACH_MACHINE, 0 },
	{ 1013, "UnitAIParkOrientState",       &makeHostedJet,        PARK_ORIENT, 1010, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1010, "UnitAILandState",             &makeHostedJet,        LAND, 1014, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1014, "UnitAIReloadAmmoState",       &makeHostedJet,        RA3JetAIUpdate::RA3_JET_RELOAD_AMMO, 1011, 1011, nullptr, 0, nullptr, 0 },
	{ 1011, "UnitAIPArkedState",           &makeParked,           0, AIR_SUCCESS, AIR_FAILURE, PARKED_CONDS, 1, nullptr, 0 },
};
const SageFsm::MachineDef RETURN_FOR_LANDING_MACHINE =
{
	"ReturnForLandingStateMachine", 0x812990, RETURN_FOR_LANDING_ROWS,
	(UnsignedShort)( sizeof(RETURN_FOR_LANDING_ROWS) / sizeof(RETURN_FOR_LANDING_ROWS[0]) )
};

/// (F10) the helicopters' attack children (modes 1 / 2 / 13: 827490 -> 81E420, 8274C0 -> 81E720, 8274F0 inline; r22
/// 22.3.1 / 22.3.3, E1): F3's states, after a take-off (1002)
const SageFsm::CondDef HELI_ATTACK_AIM_CONDS[] =
{
	{ &attackRelationshipChanged, AIR_SUCCESS, 0, "relationship changed (7F2610)" },
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (80DB20)" },
	{ &attackNotAllowed,          AIR_FAILURE, 0, "may not attack (7F22E0)" },
	{ &attackOutOfRange,          1,           0, "out of range, weapon idle (81C520, the object's: S4 resolved)" },
};
/// (C5A3F0, C5A5B0, E2: their argument is 0, C5A6D0's 1) in range as anybody else, but whether it may stop where it is (7FDA80) is not asked of what flies: it
/// begins to shoot over another's place too. CSE_RA3_HELI_STOP_HERE_OLD=1: asked, as of a unit on the ground
static Bool heliInRange( State *state, Int arg )
{
	return attackInRange( state, stateOf112( CSE_LOGIC_ENV("CSE_RA3_HELI_STOP_HERE_OLD") ) ? arg : 1 );
}
const SageFsm::CondDef HELI_FORCE_MOVE_CONDS[] =
{
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (80DB20)" },
	{ &forceAttackNotAllowed,     AIR_FAILURE, 0, "may not attack (7F2320)" },
	{ &heliInRange,               91,          0, "in range (81C350)" },
};
const SageFsm::CondDef HELI_ATTACK_MOVE_CONDS[] =
{
	{ &attackRelationshipChanged, 86,          0, "relationship changed (7F2610)" },
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (80DB20)" },
	{ &attackNotAllowed,          AIR_FAILURE, 0, "may not attack (7F22E0)" },
	{ &heliInRange,               91,          0, "in range (81C350)" },
};
const SageFsm::StateDef HELI_ATTACK_OBJECT_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",            &makeHostedJet,    TAKE_OFF, 91, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 91,   "UnitAIAimFireAtObjectState",    &makeAimFire,      AIM_OBJECT, AIR_SUCCESS, AIR_FAILURE, HELI_ATTACK_AIM_CONDS, 4, nullptr, 0 },
	{ 1,    "UnitAIMoveToAttackObjectState", &makeMoveToAttack, AIM_OBJECT, 91, AIR_FAILURE, HELI_ATTACK_MOVE_CONDS, 4,
		&MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
	{ 86,   "JetAIMoveToGoalState",          &makeMoveToGoal,   0, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, &JET_MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::StateDef HELI_FORCE_ATTACK_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",            &makeHostedJet,    TAKE_OFF, 91, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 91,   "UnitAIAimFireAtObjectState",    &makeAimFire,      AIM_FORCE_OBJECT, AIR_SUCCESS, AIR_FAILURE, FORCE_ATTACK_AIM_CONDS, 3,
		nullptr, 0 },
	{ 1,    "UnitAIMoveToAttackObjectState", &makeMoveToAttack, AIM_FORCE_OBJECT, 91, AIR_FAILURE, HELI_FORCE_MOVE_CONDS, 3,
		&MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
};
/// (8274F0, E1: C5A51C and C5A4FC have one condition each, 7F22B0 is a ground unit's 8233C0's alone) CSE_RA3_HELI_POINT_ZONE_OLD=1: asked of a helicopter too
static Bool heliPositionNotAllowed( State *state, Int arg )
{
	return !stateOf112( CSE_LOGIC_ENV("CSE_RA3_HELI_POINT_ZONE_OLD") ) && attackPositionNotAllowed( state, arg );
}
const SageFsm::CondDef HELI_POSITION_AIM_CONDS[] =
{
	{ &attackPositionOutOfRange, 1, 0, "out of range, weapon idle (81C5E0)" },
	{ &heliPositionNotAllowed, AIR_FAILURE, 0, "may not attack, before 1.12's rows" },
};
const SageFsm::CondDef HELI_POSITION_MOVE_CONDS[] =
{
	{ &attackPositionInRange, 92, 0, "in range (81C560)" },
	{ &heliPositionNotAllowed, AIR_FAILURE, 0, "may not attack, before 1.12's rows" },
};
const SageFsm::StateDef HELI_ATTACK_POSITION_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",              &makeHostedJet,    TAKE_OFF, 92, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 92,   "UnitAIAimFireAtPositionState",    &makeAimFire,      AIM_POSITION, AIR_SUCCESS, AIR_FAILURE, HELI_POSITION_AIM_CONDS, 2,
		nullptr, 0 },
	{ 1,    "UnitAIMoveToAttackPositionState", &makeMoveToAttack, AIM_POSITION, 92, AIR_FAILURE, HELI_POSITION_MOVE_CONDS, 2,
		&MOVE_TO_ATTACK_POSITION_MACHINE, 0 },
};
#define AIR_MACHINE( name, ctor, rows ) { name, ctor, rows, (UnsignedShort)( sizeof(rows) / sizeof(rows[0]) ) }
const SageFsm::MachineDef HELI_ATTACK_OBJECT_MACHINE = AIR_MACHINE( "HeliAttackObjectStateMachine", 0x81E420, HELI_ATTACK_OBJECT_ROWS );
const SageFsm::MachineDef HELI_FORCE_ATTACK_MACHINE =
	AIR_MACHINE( "HeliForceAttackStaticObjectStateMachine", 0x81E720, HELI_FORCE_ATTACK_ROWS );
const SageFsm::MachineDef HELI_ATTACK_POSITION_MACHINE =
	AIR_MACHINE( "HeliAttackPositionStateMachine", 0x8274F0, HELI_ATTACK_POSITION_ROWS );

/// (F10) the jets' attack children (modes 4 / 14: 81E0B0 -> 812120 at a target in the air, else 811FC0; 81E120 ->
/// 8124E0 / 8123D0; 81E180 inline; E1): no aiming state, 1 again after each pass (the root's weapon set fires on the
/// way: F3 old way 3); 812120 / 8124E0's strafe (80DD30 -> 2000 -> 2001, S5)
const SageFsm::CondDef JET_STATIC_CONDS[] =
{
	{ &attackRelationshipChanged, 86,          0, "relationship changed (7F2610)" },
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (80DB20)" },
	{ &attackNotAllowed,          AIR_FAILURE, 0, "may not attack (7F22E0)" },
};
const SageFsm::CondDef JET_AIRCRAFT_CONDS[] =
{
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (80DB20)" },
	{ &attackNotAllowed,          AIR_FAILURE, 0, "may not attack (7F22E0)" },
	{ &tooCloseToStrafe,          2000,        0, "too close (80DD30: 0.75 x AttackPathTrailDistance)" },
};
const SageFsm::CondDef JET_FORCE_STATIC_CONDS[] =
{
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (80DB20)" },
	{ &forceAttackNotAllowed,     AIR_FAILURE, 0, "may not attack (7F2320)" },
};
const SageFsm::CondDef JET_FORCE_AIRCRAFT_CONDS[] =
{
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (80DB20)" },
	{ &forceAttackNotAllowed,     AIR_FAILURE, 0, "may not attack (7F2320)" },
	{ &tooCloseToStrafe,          2000,        0, "too close (80DD30: 0.75 x AttackPathTrailDistance)" },
};
const SageFsm::StateDef JET_ATTACK_STATIC_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",            &makeHostedJet,    TAKE_OFF, 1, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,    "UnitAIMoveToAttackObjectState", &makeMoveToAttack, AIM_OBJECT, 1, AIR_FAILURE, JET_STATIC_CONDS, 3,
		&MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
	{ 86,   "JetAIMoveToGoalState",          &makeMoveToGoal,   0, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, &JET_MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::StateDef JET_ATTACK_AIRCRAFT_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",            &makeHostedJet,    TAKE_OFF, 1, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,    "UnitAIMoveToAttackObjectState", &makeMoveToAttack, AIM_OBJECT, 1, AIR_FAILURE, JET_AIRCRAFT_CONDS, 3,
		&MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
	{ 2000, "UnitAIGetStrafePositionState",  &makeAirRunPoint,  RUN_STRAFE, 2001, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2001, "UnitAIMoveToGoalState",         &makeMoveToGoal,   0, 1, AIR_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::StateDef JET_FORCE_STATIC_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",            &makeHostedJet,    TAKE_OFF, 1, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,    "UnitAIMoveToAttackObjectState", &makeMoveToAttack, AIM_FORCE_OBJECT, 1, AIR_FAILURE, JET_FORCE_STATIC_CONDS, 2,
		&MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
};
const SageFsm::StateDef JET_FORCE_AIRCRAFT_ROWS[] =
{
	{ 1,    "UnitAIMoveToAttackObjectState", &makeMoveToAttack, AIM_FORCE_OBJECT, 1, AIR_FAILURE, JET_FORCE_AIRCRAFT_CONDS, 3,
		&MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
	{ 2000, "UnitAIGetStrafePositionState",  &makeAirRunPoint,  RUN_STRAFE, 2001, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2001, "UnitAIMoveToGoalState",         &makeMoveToGoal,   0, 1, AIR_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::StateDef JET_ATTACK_POSITION_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",              &makeHostedJet,    TAKE_OFF, 1, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,    "UnitAIMoveToAttackPositionState", &makeMoveToAttack, AIM_POSITION, 1, AIR_FAILURE, nullptr, 0,
		&MOVE_TO_ATTACK_POSITION_MACHINE, 0 },
};
const SageFsm::MachineDef JET_ATTACK_STATIC_MACHINE = AIR_MACHINE( "JetAttackStaticObjectStateMachine", 0x811FC0, JET_ATTACK_STATIC_ROWS );
const SageFsm::MachineDef JET_ATTACK_AIRCRAFT_MACHINE = AIR_MACHINE( "JetAttackAircraftStateMachine", 0x812120, JET_ATTACK_AIRCRAFT_ROWS );
const SageFsm::MachineDef JET_FORCE_STATIC_MACHINE =
	AIR_MACHINE( "JetForceAttackStaticObjectStateMachine", 0x8123D0, JET_FORCE_STATIC_ROWS );
const SageFsm::MachineDef JET_FORCE_AIRCRAFT_MACHINE =
	AIR_MACHINE( "JetForceAttackAircraftStateMachine", 0x8124E0, JET_FORCE_AIRCRAFT_ROWS );
const SageFsm::MachineDef JET_ATTACK_POSITION_MACHINE =
	AIR_MACHINE( "JetAttackPositionStateMachine", 0x81E180, JET_ATTACK_POSITION_ROWS );

/// (F10) the dive bomber's (mode 15: 81E020 / 81E050 / 81E080 -> 8118F0 for all three, E1): take off, 2000 far enough
/// (-> 85, else 1 the initial run: 7FFC40), 85 the attack path, 86 the dive (7FFB60), 2001 the follow-through (7FFA40),
/// 85 again: one pass after another. The places: S5. 7FFB60's 1 (UnitAIMoveToGoalState, 7F6D00 / 7F49B0 / 7EF320 /
/// 7F6D30, the hand row: no child given) with 803CB0, the class's child (gen_fsm_table.py's too)
const SageFsm::CondDef DIVE_CONDS[] =
{
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (80DB20)" },
	{ &attackNotAllowed,          AIR_FAILURE, 0, "may not attack (7F22E0)" },
};
const SageFsm::StateDef INITIAL_RUN_ROWS[] =
{
	{ 85, "UnitAIGetInitialRunPositionState", &makeAirRunPoint, RUN_INITIAL, 1, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,  "UnitAIMoveToGoalState",            &makeMoveToGoal,  0, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::StateDef FOLLOW_THROUGH_ROWS[] =
{
	{ 85, "UnitAIGetFollowThroughPositionState", &makeAirRunPoint, RUN_FOLLOW_THROUGH, 1, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,  "UnitAIMoveToGoalState",               &makeMoveToGoal,  0, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::StateDef DIVE_BOMB_ROWS[] =
{
	{ 1,  "UnitAIMoveToGoalState",               &makeMoveToGoal,  0, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::MachineDef INITIAL_RUN_MACHINE = AIR_MACHINE( "MoveToInitialRunStateMachine", 0x7FFC40, INITIAL_RUN_ROWS );
const SageFsm::MachineDef FOLLOW_THROUGH_MACHINE = AIR_MACHINE( "MoveToFollowThroughStateMachine", 0x7FFA40, FOLLOW_THROUGH_ROWS );
const SageFsm::MachineDef DIVE_BOMB_MACHINE = AIR_MACHINE( "MoveToGoalDiveBombStateMachine", 0x7FFB60, DIVE_BOMB_ROWS );
const SageFsm::StateDef DIVE_ATTACK_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",          &makeHostedJet,        TAKE_OFF, 2000, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2000, "UnitAICheckFarEnoughState",   &makeAirRunPoint,      RUN_FAR_ENOUGH, 85, 1, nullptr, 0, nullptr, 0 },
	{ 1,    "AIMoveToInitialRunState",     &makeMoveToGoal,       0, 85, AIR_FAILURE, DIVE_CONDS, 2, &INITIAL_RUN_MACHINE, 0 },
	{ 85,   "UnitAICreateAttackPathState", &makeCreateAttackPath, 0, 86, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 86,   "AIMoveToGoalDiveBombState",   &makeMoveToGoal,       0, 2001, AIR_FAILURE, DIVE_CONDS, 2, &DIVE_BOMB_MACHINE, 0 },
	{ 2001, "AIMoveToFollowThroughState",  &makeMoveToGoal,       0, 85, AIR_FAILURE, DIVE_CONDS, 2, &FOLLOW_THROUGH_MACHINE, 0 },
};
const SageFsm::MachineDef DIVE_ATTACK_MACHINE = AIR_MACHINE( "JetDiveAttackAircraftStateMachine", 0x8118F0, DIVE_ATTACK_ROWS );

/// Uprising GunshipJetAIStateMachine attack children (mode 16: 0x82CE30 GunshipJetAttackObjectStateMachine,
/// 0x82CF90 GunshipJetAttackPositionStateMachine): 1002 take off -> 1 move to clockwise tangent orbit point -> 91/92 orbit and fire.
const SageFsm::CondDef GUNSHIP_MOVE_CONDS[] =
{
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (81BBC0)" },
	{ &attackNotAllowed,          AIR_FAILURE, 0, "may not attack (7FF920)" },
};
const SageFsm::StateDef GUNSHIP_MOVE_TO_ATTACK_OBJECT_ROWS[] =
{
	{ 83,   "UnitAIStartMoveState",               &makeStartMove,        0, 85,   EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 85,   "AIGunshipCreateAttackPathState",     &makeCreateAttackPath, 0, 2000, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2000, "UnitAIIsBlockedByWall",              &makeWallGap,          0, 10,   37, nullptr, 0, nullptr, 0 },
	{ 10,   "UnitAIAttackBlockingObjectState",    &makeWallGap,          0, 83,   83, nullptr, 0, nullptr, 0 },
	{ 37,   "UnitAIRotateToPathState",            &makeRotateToPath,     0, 86,   86, MOVE_TO_ATTACK_OBJECT_CONDS, 3, nullptr, 0 },
	{ 86,   "UnitAIMoveOnPathState",              &makeMoveToGoalOnPath, 0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE,
		MOVE_TO_ATTACK_OBJECT_CONDS, 3, nullptr, 0 },
	{ 84,   "UnitAISetGoalPositionToTargetState", &makeSetGoalToTarget,  0, 83,   EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef GUNSHIP_MOVE_TO_ATTACK_OBJECT_MACHINE =
	AIR_MACHINE( "GunshipMoveToAttackObjectStateMachine", 0x81FCF0, GUNSHIP_MOVE_TO_ATTACK_OBJECT_ROWS );
const SageFsm::StateDef GUNSHIP_MOVE_TO_ATTACK_POSITION_ROWS[] =
{
	{ 83, "UnitAIStartMoveState",           &makeStartMove,        0, 85, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 85, "AIGunshipCreateAttackPathState", &makeCreateAttackPath, 0, 37, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 37, "UnitAIRotateToPathState",        &makeRotateToPath,     0, 86, 86, MOVE_TO_ATTACK_POSITION_CONDS, 1, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",          &makeMoveToGoalOnPath, 0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE,
		MOVE_TO_ATTACK_POSITION_CONDS, 1, nullptr, 0 },
};
const SageFsm::MachineDef GUNSHIP_MOVE_TO_ATTACK_POSITION_MACHINE =
	AIR_MACHINE( "GunshipMoveToAttackPositionStateMachine", 0x81FE20, GUNSHIP_MOVE_TO_ATTACK_POSITION_ROWS );
const SageFsm::CondDef GUNSHIP_AIM_CONDS[] =
{
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (81BBC0)" },
	{ &attackNotAllowed,          AIR_FAILURE, 0, "may not attack / hidden (7FF960)" },
};
const SageFsm::CondDef GUNSHIP_FORCE_CONDS[] =
{
	{ &attackTargetGone,          AIR_FAILURE, 0, "target gone (81BBC0)" },
	{ &forceAttackNotAllowed,     AIR_FAILURE, 0, "may not attack (7F2320)" },
};
const SageFsm::StateDef GUNSHIP_ATTACK_OBJECT_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",               &makeHostedJet,    TAKE_OFF,   1,           AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,    "AIGunshipMoveToAttackObjectState", &makeMoveToAttack, AIM_OBJECT, 91,          AIR_FAILURE, GUNSHIP_MOVE_CONDS, 2,
		&GUNSHIP_MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
	{ 91,   "AIGunshipAimFireAtObjectState",    &makeAimFire,      AIM_OBJECT, AIR_SUCCESS, AIR_FAILURE, GUNSHIP_AIM_CONDS, 2, nullptr, 0 },
};
const SageFsm::StateDef GUNSHIP_FORCE_ATTACK_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",               &makeHostedJet,    TAKE_OFF,         1,           AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,    "AIGunshipMoveToAttackObjectState", &makeMoveToAttack, AIM_FORCE_OBJECT, 91,          AIR_FAILURE, GUNSHIP_FORCE_CONDS, 2,
		&GUNSHIP_MOVE_TO_ATTACK_OBJECT_MACHINE, 0 },
	{ 91,   "AIGunshipAimFireAtObjectState",    &makeAimFire,      AIM_FORCE_OBJECT, AIR_SUCCESS, AIR_FAILURE, GUNSHIP_FORCE_CONDS, 2, nullptr, 0 },
};
const SageFsm::StateDef GUNSHIP_ATTACK_POSITION_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",                 &makeHostedJet,    TAKE_OFF,     1,           AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,    "AIGunshipMoveToAttackPositionState", &makeMoveToAttack, AIM_POSITION, 92,          AIR_FAILURE, nullptr, 0,
		&GUNSHIP_MOVE_TO_ATTACK_POSITION_MACHINE, 0 },
	{ 92,   "AIGunshipAimFireAtPositionState",    &makeAimFire,      AIM_POSITION, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef GUNSHIP_ATTACK_OBJECT_MACHINE =
	AIR_MACHINE( "GunshipJetAttackObjectStateMachine", 0x82CE30, GUNSHIP_ATTACK_OBJECT_ROWS );
const SageFsm::MachineDef GUNSHIP_FORCE_ATTACK_MACHINE =
	AIR_MACHINE( "GunshipJetAttackObjectStateMachine", 0x82CE30, GUNSHIP_FORCE_ATTACK_ROWS );
const SageFsm::MachineDef GUNSHIP_ATTACK_POSITION_MACHINE =
	AIR_MACHINE( "GunshipJetAttackPositionStateMachine", 0x82CF90, GUNSHIP_ATTACK_POSITION_ROWS );
#undef AIR_MACHINE

/// (F10) the aircraft's factories of the attack children (attackChild, the main machines' +0x50 / +0x54 / +0x58)
const SageFsm::MachineDef *aircraftAttackChild( Int mode, Int slot, const Object *target )
{
	if ( mode == 16 && rauGunshipFsmOn() )
		return slot == ATTACK_OBJECT_SLOT ? &GUNSHIP_ATTACK_OBJECT_MACHINE
			: slot == FORCE_ATTACK_SLOT ? &GUNSHIP_FORCE_ATTACK_MACHINE : &GUNSHIP_ATTACK_POSITION_MACHINE;
	if ( mode == 15 )
		return &DIVE_ATTACK_MACHINE;
	if ( mode == 4 || mode == 14 || mode == 16 )
	{
		const Bool air = target != nullptr && target->isAirborneTarget();
		return slot == ATTACK_OBJECT_SLOT ? ( air ? &JET_ATTACK_AIRCRAFT_MACHINE : &JET_ATTACK_STATIC_MACHINE )
			: slot == FORCE_ATTACK_SLOT ? ( air ? &JET_FORCE_AIRCRAFT_MACHINE : &JET_FORCE_STATIC_MACHINE ) : &JET_ATTACK_POSITION_MACHINE;
	}
	return slot == ATTACK_OBJECT_SLOT ? &HELI_ATTACK_OBJECT_MACHINE
		: slot == FORCE_ATTACK_SLOT ? &HELI_FORCE_ATTACK_MACHINE : &HELI_ATTACK_POSITION_MACHINE;
}

/// a native row: the original's class for that number (param: the Generals AIStateType it stands for, the translation's)
#define NATIVE( state, origClass, make, conds, numConds, flags ) \
	{ ra3Of( state ), origClass, make, (Int)( state ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), conds, numConds, nullptr, flags }

/// a native row with a child machine (success and failure the idle state, as NATIVE)
#define NATIVE_CHILD( state, origClass, make, child ) \
	{ ra3Of( state ), origClass, make, (Int)( state ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, child, 0 }

/// a neutral row: Generals' state of that AIStateType, under Red Alert 3's number, its success and failure as Generals'
#define NEUTRAL( state, success, failure ) \
	{ ra3Of( state ), nullptr, &SageFsm::makeGenerals, (Int)( state ), ra3Of( success ), ra3Of( failure ), nullptr, 0, nullptr, 0 }

//-------------------------------------------------------------------------------------------------
// The rows of 1.12's roots that these have not (the tables read from the builders, who gives each number read from the orders 787500 takes, E1 + E2):
//  mode 7 (810BD0). 52 UnitAIFollowPathState: 6's class and machine, and our orders give 6. 68 UnitAIPrepareForBoardingState (7F7090: comes for who
//   wants in, waits at the beach, goes off again: UnitAIDepartBeach 802130, status 167): only the order 75 sets it (71BAC0 -> 6D9780), which 796E70 makes
//   for a SHIP with a contain, or an AIRCRAFT without the KindOf 251. The one SHIP of both games with a contain is AlliedAntiStructureShip, a
//   SlaughterHordeContain for its own drones, which come home by mode 14's 54; the one such aircraft that gets it is the Twinblade, whose 68 is
//   HELI_TRANSPORT_ROWS. 88, 78, 90 (cover): only 71B200 gives 78, for FindCoverBehavior's (761C60) and a squad's (74E4B0): neither game has one.
//  mode 0 (816990). 62 and 75 (to a place, and out there): only the order 78 (76DA90), whose four senders all ask 7A8B80 first, which is always
//   no. 65 AIFollowPathAndEvacuateState and 71 AIFollowWaypointPathStateAndEvacuate (its way ends where the ground does, and they get out): no order has
//   their number. 68 and 69: as mode 7's 68, and nothing in mode 0 has a contain. 79, 80: 16's machine by what is guarded.
//   19, 20, 21, 23, 32, 43, 45 to 51, 53, 56, 57, 58, 61, 63, 64, 66, 67, 70, 72, 73 and 78 are for those who shoot, fear, go in squads, combine, are in
//   something or burn: none of mode 0's objects (civilians, their cars, a few buildings, the PlayerSpellBook) does
//  the aircraft. 1001: no number for it anywhere (see above); 1007 the same, its row is here for CSE_RA3_PARKING_PLACE_OLD's way out
//-------------------------------------------------------------------------------------------------

/// AIStateMachine's constructor (AIStates.cpp), row for row (the first is the default state); F1: 0, 13, 42 native
/// (their success and failure the original's, mode 7: 0 and 0, as Generals')
const SageFsm::StateDef ROOT_ROWS[] =
{
	NATIVE( AI_IDLE, "UnitAIIdleState", &makeIdle, IDLE_CONDS, 4, SageFsm::SF_IDLE ),
	NEUTRAL( AI_MOVE_TO,                                   AI_IDLE,                     AI_IDLE ),
	// (M3 item 3) 26 native: 803120's child (giving way); its success and failure the original's, 0 and 0
	NATIVE_CHILD( AI_MOVE_OUT_OF_THE_WAY, "UnitAIMoveOutOfTheWayState", &makeMoveOutOfTheWay, &MOVE_OUT_OF_THE_WAY_MACHINE ),
	NEUTRAL( AI_MOVE_AND_TIGHTEN,                          AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_MOVE_AWAY_FROM_REPULSORS,                  AI_WANDER_IN_PLACE,          AI_WANDER_IN_PLACE ),
	NEUTRAL( AI_WANDER_IN_PLACE,                           AI_MOVE_AWAY_FROM_REPULSORS, AI_MOVE_AWAY_FROM_REPULSORS ),
	NEUTRAL( AI_ATTACK_MOVE_TO,                            AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM,        AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, AI_IDLE,                     AI_IDLE ),

	NEUTRAL( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM,              AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS,       AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT,        AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT, AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_PATH,                               AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FOLLOW_EXITPRODUCTION_PATH,                AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_MOVE_AND_EVACUATE,                         AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_MOVE_AND_EVACUATE_AND_EXIT,                AI_MOVE_AND_DELETE,          AI_MOVE_AND_DELETE ),
	// (S-F part 2) the original's 30 UnitAIMoveToAndDeleteState: not reached in multiplayer data (above): neutral as before
	NEUTRAL( AI_MOVE_AND_DELETE,                           AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_WAIT,                                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACK_POSITION,                           AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACK_OBJECT,                             AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FORCE_ATTACK_OBJECT,                       AI_IDLE,                     AI_IDLE ),

	NEUTRAL( AI_ATTACK_AND_FOLLOW_OBJECT,                  AI_IDLE,                     AI_IDLE ),
	// (S-F part 2) the original's 22 UnitAIAttackSquadState: only map scripts give it (above): neutral as before
	NEUTRAL( AI_ATTACK_SQUAD,                              AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_WANDER,                                    AI_IDLE,                     AI_MOVE_AWAY_FROM_REPULSORS ),
	NEUTRAL( AI_PANIC,                                     AI_IDLE,                     AI_MOVE_AWAY_FROM_REPULSORS ),
	NATIVE( AI_DEAD, "UnitAIDeadState", &makeDead, nullptr, 0, 0 ),
	NEUTRAL( AI_DOCK,                                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ENTER,                                     AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_EXIT,                                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_EXIT_INSTANTLY,                            AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_GUARD,                                     AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_GUARD_TUNNEL_NETWORK,                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_GUARD_RETALIATE,                           AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_HUNT,                                      AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_ATTACK_AREA,                               AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FACE_OBJECT,                               AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_FACE_POSITION,                             AI_IDLE,                     AI_IDLE ),
	NEUTRAL( AI_PICK_UP_CRATE,                             AI_IDLE,                     AI_IDLE ),

	NEUTRAL( AI_RAPPEL_INTO,                               AI_IDLE,                     AI_IDLE ),
	NATIVE( AI_BUSY, "UnitAIBusyState", &makeBusy, nullptr, 0, SageFsm::SF_BUSY ),
};

//-------------------------------------------------------------------------------------------------
// 96 UnitAIDoSpecialPowerState (vtable C54CA8, E1: enter 7F56E0, update 7EEA00, exit 7EEA40). The power is the machine's +112 (6018B0; here
// SageFsm::takeCommandArg). Enter: the target the machine's goal, none for a power with DO_NOT_REACQUIRE_TARGET (0x4000000) or unknown (839C30);
// the goal is what the unit was attacking when it was told (787EC0), not what the power is for. Update: the module of the power (6DDC40) has its
// update module still at it (70A540): go on, else failure. (A unit without such a module would stay for good: none is told so.) Exit: every
// ability of that power still at it is called off (vt+144 = 773E10 with 0, 1)
//-------------------------------------------------------------------------------------------------

/// (F7) CSE_RA3_SPECIALPOWER96_OLD=1: no 96 row; the abilities make their units busy (42), as before (S3-3)
Bool specialPower96Old()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_SPECIALPOWER96_OLD") && CSE_LOGIC_ENV("CSE_RA3_SPECIALPOWER96_OLD")[0] == '1';
	return old;
}

/// With CSE_RA3_ABILITY_END_LEAVES_OLD=1 or CSE_RA3_CHOOSER_OLD=1 only (abilityEndLeaves): 96's end lets its target go.
/// CSE_RA3_ABILITY_TARGET_LEAK_OLD=1: not
static Bool ra3TargetLeakOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_ABILITY_TARGET_LEAK_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// the same, of an enemy it can attack: CSE_RA3_ABILITY_REACQUIRE_OLD=1: gone too, and a power with DO_NOT_REACQUIRE_TARGET has a target
static Bool ra3AbilityReacquireOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_ABILITY_REACQUIRE_OLD" );
	return ra3TargetLeakOn() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3AbilityNoTarget( UnsignedInt power )
{
	if ( power == 0 || !ra3AbilityReacquireOn() || !TheRA3SpecialPowerStore )
		return FALSE;
	const RA3SpecialPowerTemplate *t = TheRA3SpecialPowerStore->findSpecialPowerTemplateByID( power );
	return t == nullptr || t->ra3DoNotReacquireTarget();		// (7F56E0: of an unknown power none too)
}

/// (7EEA00, 7EEA40, E1) the end of 96 touches no target: RA3TargetRecord (837E90) and 0's idle see to it. CSE_RA3_ABILITY_END_LEAVES_OLD=1: 96 does
static Bool abilityEndLeaves()
{
	return RA3TargetRecord::on() && RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_ABILITY_END_LEAVES_OLD") );
}

static Bool ra3AbilityKeepsTarget( Object *owner, Object *goal )
{
	if ( !ra3AbilityReacquireOn() || owner == nullptr || goal == nullptr || goal->isEffectivelyDead() || goal->isDestroyed() )
		return FALSE;
	const AIUpdateInterface *ai = owner->getAI();
	if ( ai == nullptr || ai->getCurrentVictim() != goal || owner->isKindOf( KINDOF_HARVESTER ) )
		return FALSE;
	// CustomSageEngine (rules 4, Route 1 R1-4 12-19: ABILITY_POST_TARGET_EXACT; E268-D9 / D10, 830470 lines 1578-1595 + 7EED50, E2)
	// 95 UnitAIHoldFireState never runs 830470 (and 7EED50 -> 7053A0 clears targets); 830470 also skips re-attack while disabled
	if ( RA3Weapon::ra3AbilityPostTargetExactOn() )
	{
		if ( RA3AIUpdateInterface::fromAI(ai)->isRA3HoldFire() )
			return FALSE;
		// (830470, E1: types 4 and 2, and 8, which is not one of ours)
		if ( RA3ObjectExtension::userParalyzed() == DISABLED_SUBDUED )
		{
			if ( owner->isDisabledByType( DISABLED_PARALYZED ) || owner->isDisabledByType( DISABLED_EMP ) )
				return FALSE;
		}
		else if ( owner->isDisabledByType( DISABLED_PARALYZED ) || owner->isDisabledByType( DISABLED_HELD ) ||
			owner->isDisabledByType( DISABLED_EMP ) || owner->isDisabledByType( DISABLED_SUBDUED ) ||
			owner->isDisabledByType( DISABLED_UNMANNED ) )
			return FALSE;
	}
	const Bool keeps = owner->getRelationship( goal ) == ENEMIES &&
		owner->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, goal, CMD_FROM_AI ) != ATTACKRESULT_NOT_POSSIBLE;
	static const bool tell = getenv( "CSE_RA3_ABILITY" ) && getenv( "CSE_RA3_ABILITY" )[0] == '1';
	if ( tell && keeps )
		fprintf( stderr, "[ra3ability] frame %u %s %u: 96 over: its target %u kept (an enemy it can attack)\n", TheGameLogic->getFrame(),
			owner->getTemplate()->getName().str(), (unsigned)owner->getID(), (unsigned)goal->getID() );
	return keeps;
}

class RA3DoSpecialPowerState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DoSpecialPowerState, "RA3DoSpecialPowerState" )
public:
	RA3DoSpecialPowerState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_power( 0 ) { }
	virtual StateReturnType onEnter() override
	{
		m_power = (UnsignedInt)SageFsm::takeCommandArg();
		Object *obj = getMachineOwner();
		// CustomSageEngine (rules 4, E268 12-16, ABILITY_REACQUIRE: R52A-27, E2) a power with DO_NOT_REACQUIRE_TARGET: no target (ra3AbilityNoTarget)
		setAttackTarget( obj, ( m_power && !ra3AbilityNoTarget( m_power ) ) ? getMachineGoalObject() : nullptr, FALSE );
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override
	{
		// (rules 4, R40D-5) or a toggle of the power unpacking or packing up (RA3ToggleAbilityUpdate::ra3FlowActiveFor: none with
		// CSE_RA3_TOGGLE_FLOW_OLD=1)
		if ( RA3SpecialAbilityUpdate::activeFor( getMachineOwner(), m_power ) || RA3ToggleAbilityUpdate::ra3FlowActiveFor( getMachineOwner(), m_power ) )
			return STATE_CONTINUE;
		abilityOver();
		return STATE_FAILURE;
	}
	/// its ability is over: its target stays (abilityEndLeaves); before, it went, or stayed
	void abilityOver()
	{
		if ( abilityEndLeaves() )
			return;
		// (the old ways: ra3TargetLeakOn, ra3AbilityReacquireOn)
		if ( ra3AbilityKeepsTarget( getMachineOwner(), getMachineGoalObject() ) || !ra3TargetLeakOn() )
			return;
		Object *owner = getMachineOwner();
		Object *goal = getMachineGoalObject();
		AIUpdateInterface *ai = owner->getAI();
		const Bool victim = goal != nullptr && ai != nullptr && ai->getCurrentVictim() == goal;
		if ( victim )
			setAttackTarget( owner, nullptr, FALSE );
		if ( goal != nullptr )
			getMachine()->setGoalObject( nullptr );
		static const bool tell = getenv( "CSE_RA3_ABILITY" ) && getenv( "CSE_RA3_ABILITY" )[0] == '1';
		if ( tell && goal != nullptr )
			fprintf( stderr, "[ra3ability] frame %u %s %u: 96 over: its target %u let go (%s)\n", TheGameLogic->getFrame(),
				owner->getTemplate()->getName().str(), (unsigned)owner->getID(), (unsigned)goal->getID(),
				victim ? "the victim and the goal object" : "the goal object" );
	}
	/// 7EEA40 (E1): each ability of its power that is under way (+56 not 0) is aborted, 773E10 with 0 and 1, whoever gave the order it goes by: a drone called
	/// back, one lifted or drawn away as it unpacks too. What starts ends the same one first (73F6E0's lock: RA3SpecialAbilityUpdate::takeUnit), and one that is
	/// over is under way no more (799660). CSE_RA3_POWER_LEFT_OLD=1: not by a module's order
	virtual void onExit( StateExitType status ) override
	{
		if ( RA3Orders::givingModuleOrder() && !stateOf112( CSE_LOGIC_ENV("CSE_RA3_POWER_LEFT_OLD") ) )
			return;
		// (ours: those few that have no machine of their own yet, and the old toggles, walk by orders to their unit; these do not end them)
		const Bool byAbility = RA3Orders::givingAbilityOrder() || RA3Orders::givingAbilityApproach();
		RA3SpecialAbilityUpdate::callOffFor( getMachineOwner(), m_power, !byAbility );
		// (rules 4, R40D-5) a toggle's sequence too (773E10's abort: no switch not made yet, nothing given back)
		if ( !byAbility )
			RA3ToggleAbilityUpdate::ra3FlowCallOffFor( getMachineOwner(), m_power );
	}
	UnsignedInt getPower() const { return m_power; }
protected:
	virtual void crc( Xfer *xfer ) override { }
	/** Xfer Method
		* Version Info
		* 1: Initial version: the power's id
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferUnsignedInt( &m_power );
	}
	virtual void loadPostProcess() override { }
private:
	UnsignedInt m_power;	///< the original's state+32: the power's id (machine+112)
};
RA3DoSpecialPowerState::~RA3DoSpecialPowerState() { }

State *makeDoSpecialPower( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3DoSpecialPowerState)( machine, def ); }

#include "RA3FsmTableAbility.inl"

/// 7EDA50 (96 -> 0 of 810BD0, E1): no such power, or 6FB480: status 6 NO_SPECIAL_ABILITY, or status 215 SCRAMBLED unless the power has
/// CAN_NOT_BE_SCRAMBLED (0x10000000)
Bool specialPowerDropped( State *state, Int arg )
{
	const RA3DoSpecialPowerState *s = static_cast<const RA3DoSpecialPowerState *>( state );
	if ( !TheRA3SpecialPowerStore || TheRA3SpecialPowerStore->findSpecialPowerTemplateByID( s->getPower() ) == nullptr )
		return true;
	static const Int noAbility = ra3Status( "NO_SPECIAL_ABILITY" );
	static const Int scrambled = ra3Status( "SCRAMBLED" );
	const Object *obj = state->getMachineOwner();
	// (rules 4, S-A5 SCRAMBLE_ABILITY; r35 B R35-08, E2: 6FB480) scrambled, a power with CAN_NOT_BE_SCRAMBLED (0x10000000,
	// P5) goes on; CSE_RA3_SCRAMBLE_ABILITY_OLD=1: dropped as any (as before)
	if ( !( noAbility >= 0 && RA3WeaponStatuses::isOn( obj, noAbility ) ) && RA3Pathfinder::ra3Rules4Game() &&
	     !RA3SpecialPowerTemplate::ra3ScrambleAbilityOld() )
		if ( const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore->findSpecialPowerTemplateByID( s->getPower() ) )
			if ( sp->ra3CannotBeScrambled() )
				return false;
	return ( noAbility >= 0 && RA3WeaponStatuses::isOn( obj, noAbility ) ) || ( scrambled >= 0 && RA3WeaponStatuses::isOn( obj, scrambled ) );
}

/// (F7) the 96 rows (0 / 0): modes 7 / 3 with 7EDA50, the aircraft's without (root_callbacks.tsv, E1)
const SageFsm::CondDef SPECIAL_POWER_CONDS[] = { { &specialPowerDropped, 0, 0, "no power / status 6 / 215 (7EDA50)" } };
const SageFsm::StateDef DO_SPECIAL_POWER_ROW =
	{ RA3States::DO_SPECIAL_POWER, "UnitAIDoSpecialPowerState", &makeDoSpecialPower, (Int)AI_BUSY, 0, 0, SPECIAL_POWER_CONDS, 1, nullptr, 0 };
const SageFsm::StateDef DO_SPECIAL_POWER_AIR_ROW =
	{ RA3States::DO_SPECIAL_POWER, "UnitAIDoSpecialPowerState", &makeDoSpecialPower, (Int)AI_BUSY, 0, 0, nullptr, 0, nullptr, 0 };

/// (F2) mode 7's native move rows (their success and failure the original's, 0 and 0): 1 UnitAIMoveToGoalState with its
/// child 803CB0; (part 2) 6 / 7 with 8026D0, 2 / 3 with 802830, 4 / 5 with 802830's Exact rows
const SageFsm::StateDef MODE7_ROWS[] =
{
	NATIVE_CHILD( AI_MOVE_TO, "UnitAIMoveToGoalState", &makeMoveToGoal, &MOVE_TO_GOAL_MACHINE ),
	NATIVE_CHILD( AI_FOLLOW_PATH, "UnitAIFollowPathState", &makeFollowPath, &FOLLOW_PATH_MACHINE ),
	NATIVE_CHILD( AI_FOLLOW_EXITPRODUCTION_PATH, "AIFollowExitProductionPathState", &makeFollowPath, &FOLLOW_PATH_MACHINE ),
	NATIVE_CHILD( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM, "UnitAIFollowWaypointPathAsTeamState", &makeFollowWaypointPath,
		&FOLLOW_WAYPOINT_PATH_MACHINE ),
	NATIVE_CHILD( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, "UnitAIFollowWaypointPathState", &makeFollowWaypointPath,
		&FOLLOW_WAYPOINT_PATH_MACHINE ),
	NATIVE_CHILD( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT, "UnitAIFollowWaypointPathExactState", &makeFollowWaypointPath,
		&FOLLOW_WAYPOINT_PATH_EXACT_MACHINE ),
	NATIVE_CHILD( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT, "UnitAIFollowWaypointPathExactState", &makeFollowWaypointPath,
		&FOLLOW_WAYPOINT_PATH_EXACT_MACHINE ),
	// (F3) the attacks: 10 / 11 / 9, their child from the main machine's factories (attackChild; the row's child, mode
	// 7's, for -dumpFsmTables); SF_ATTACK as Generals' AIAttackState (isAttacking: the ATTACKING locomotor set ...)
	{ ra3Of( AI_ATTACK_OBJECT ), "UnitAIAttackObjectState", &makeAttackObject, (Int)( AI_ATTACK_OBJECT ), ra3Of( AI_IDLE ),
		ra3Of( AI_IDLE ), nullptr, 0, &ATTACK_OBJECT_MACHINE, SageFsm::SF_ATTACK },
	{ ra3Of( AI_FORCE_ATTACK_OBJECT ), "UnitAIForceAttackObjectState", &makeAttackObject, (Int)( AI_FORCE_ATTACK_OBJECT ),
		ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, &FORCE_ATTACK_OBJECT_MACHINE, SageFsm::SF_ATTACK },
	{ ra3Of( AI_ATTACK_POSITION ), "UnitAIAttackPositionState", &makeAttackPosition, (Int)( AI_ATTACK_POSITION ), ra3Of( AI_IDLE ),
		ra3Of( AI_IDLE ), nullptr, 0, &ATTACK_POSITION_MACHINE, SageFsm::SF_ATTACK },
};
#undef NEUTRAL
#undef NATIVE_CHILD
#undef NATIVE

const SageFsm::MachineDef ROOT =
{
	"RA3Root", 0, ROOT_ROWS, (UnsignedShort)( sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) )
};

const UnsignedShort ROOT_COUNT = (UnsignedShort)( sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) );

/// (F2) mode 7 (UnitAIStateMachine, 810BD0): ROOT's rows with MODE7_ROWS native (filled when the table is registered,
/// buildUnitRoot). The other modes keep 1 neutral: the original's 1 there is another class (mode 0
/// AIStateMachine: AIMoveToState, success and failure 76; the helicopters' and jets' modes: JetAIMoveToGoalState with
/// 812610). (F2 part 2) Mode 3 (Horde) has these rows too; the miners' 9 / 10 only 1 (MINER_ROOT)
/// (F4) and after them, mode 7's roots Generals has no AIStateType for (addUnitRootRow)
const UnsignedShort RA3_ONLY_ROOTS = 22;	// 59 (F4), 79 (F5), 80 (Uprising), 77 (F9), 81, 93 / 94 / 95 (F8), 96 (F7), 54 (S-C1), 107, JET_ROWS (11)
SageFsm::StateDef s_unitRootRows[ sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) + RA3_ONLY_ROOTS ];
SageFsm::MachineDef UNIT_ROOT = { "RA3UnitRoot", 0, s_unitRootRows, ROOT_COUNT };

/// mode 0 (AIStateMachine, 816990; every unit of Command & Conquer 3's, 59CE30): ROOT's rows, then 81 (buildPlainRoot)
SageFsm::StateDef s_plainRootRows[ sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) + 7 ];
SageFsm::MachineDef PLAIN_ROOT = { "RA3Root", 0, s_plainRootRows, ROOT_COUNT };

//-------------------------------------------------------------------------------------------------
// (S-D, SM-11; IDA round 34 R34-34, smroot34.c E1 + the condition tables E2; RA3FsmTable.inl 380-384 / 754-763 the same)
// the structures' roots in place of ROOT (Generals' neutral rows with 0 / 13 / 42 native, which gave mode 6 the moves and
// attacks, and mode 5 attacks with a child that moves): mode 6 StructureAIStateMachine (7FF1D0) 0, 42, 96, 13 only; mode
// 5 OffensiveStructureAIStateMachine (81E1A0): 7FF1D0's four, its 0 replaced (with C4FA30, the stance conditions:
// STRUCT_IDLE_CONDS), then 10 UnitAIAimFireAtObjectState (C5A3B0: GARRISON_AIM_CONDS), 11 UnitAIAimForceFireAtObjectState
// (C5A370: STRUCT_FORCE_AIM_CONDS), 9 UnitAIAimFireAtPositionState, 94 UnitAIHoldGroundState (820760), 95
// UnitAIHoldFireState; every success and failure 0 (13's 13). 42 is the original's UnitAIIdleState class here (mode 7's
// is UnitAIBusyState). 10 / 11 / 9 read the root machine's goal (goalOf); their param is their AIStateType (CSE_FSM_ONLY's neutral class),
// RA3AimFireState::aim maps it. CSE_RA3_STRUCT_ROOT_OLD=1: ROOT's rows, as before
// CustomSageEngine (rules 4, E47 11-24, T22A-1 / T22A-2; CSE_RA3_STRUCT_STANCE_OLD) 0's stance conditions hold for a structure with a
// StancesBehavior (the defences: HOLD_POSITION -> 94 at its first AI update): see structStanceIs
//-------------------------------------------------------------------------------------------------
/// (S-D) 7F23C0 in the structures' root (R34-34, E1: the object's stance module at +0x380, and its stance the argument).
/// CustomSageEngine (rules 4, E47 11-24, T22A-1 / T22A-2 = R37C #9; t38t, E3: the multigunner turret 982 and the spectrum tower 990
/// put down: their StancesBehavior's first update 77D260 in that frame sets HOLD_POSITION (7640F0(2), 77D292) and the root
/// goes 0 -> 94 by this condition (60168A) in the same frame, there all game; the airfield 978 and the naval yard 991 get
/// GUARD (7640F0(0), 77D281) and stay in 0: mode 6 has no such condition; the user's data 11-24 14:30, E2: the defences'
/// StanceTemplate OffensiveStructures {HOLD_POSITION, HOLD_FIRE}) a structure with a StancesBehavior (RA3StancesBehavior,
/// imported from its StanceTemplate) on this stance holds it, when this machine has the stance's root (mode 5: 94, 95; one
/// it has not never holds: the data gives the structures no other, StanceTemplate OffensiveStructures); not while it is being made (as stanceIs: at its first AI update, under
/// construction too). CSE_RA3_STRUCT_STANCE_OLD=1 (or not rules 4): never, as before (S-D: R34-34 read that the
/// structures have no stance module)
static Bool structStanceOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_STRUCT_STANCE_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}
Bool structStanceIs( State *state, Int stance )
{
	if ( !structStanceOn() || RA3AIUpdateInterface::ra3MachineCreating() )
		return false;
	const SageMachine *machine = static_cast<const SageMachine *>( state->getMachine() );
	if ( machine->rootForStance( stance ) == INVALID_STATE_ID )
		return false;
	const Object *obj = state->getMachineOwner();
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	return ai != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3StancesApply() && RA3StancesBehavior::of( obj ) != nullptr && RA3AIUpdateInterface::fromAI(ai)->getRA3Stance() == stance &&
		RA3StancesBehavior::hasStance( obj );
}
/// 81E1A0's 0 (C4FA30, E2): 7F23C0 with 1 -> 93, 0 -> 16, 2 -> 94, 3 -> 95
const SageFsm::CondDef STRUCT_IDLE_CONDS[] =
{
	{ &structStanceIs, RA3States::AGGRESSIVE,  RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE,    "stance module, AGGRESSIVE (7F23C0)" },
	{ &structStanceIs, RA3States::GUARD,       RA3AIUpdateInterface::RA3_STANCE_GUARD,         "stance module, GUARD (7F23C0)" },
	{ &structStanceIs, RA3States::HOLD_GROUND, RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION, "stance module, HOLD_POSITION (7F23C0)" },
	{ &structStanceIs, RA3States::HOLD_FIRE,   RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE,     "stance module, HOLD_FIRE (7F23C0)" },
};
/// 81E1A0's 11 (C5A370, E2): 80DB20, 7F2320, 81C520, all -> 0
const SageFsm::CondDef STRUCT_FORCE_AIM_CONDS[] =
{
	{ &attackTargetGone,      0, 0, "target gone (80DB20)" },
	{ &forceAttackNotAllowed, 0, 0, "may not attack (7F2320)" },
	{ &garrisonOutOfRange,    0, 0, "out of range, weapon idle (81C520)" },
};
/// 7FF1D0 StructureAIStateMachine (mode 6)
const SageFsm::StateDef STRUCTURE_ROOT_ROWS[] =
{
	{ ra3Of( AI_IDLE ), "UnitAIIdleState", &makeIdle, (Int)( AI_IDLE ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, nullptr,
		SageFsm::SF_IDLE },
	{ ra3Of( AI_BUSY ), "UnitAIIdleState", &makeIdle, (Int)( AI_BUSY ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, nullptr,
		SageFsm::SF_IDLE },
	{ RA3States::DO_SPECIAL_POWER, "UnitAIDoSpecialPowerState", &makeDoSpecialPower, (Int)AI_BUSY, 0, 0, nullptr, 0, nullptr, 0 },
	{ ra3Of( AI_DEAD ), "UnitAIDeadState", &makeDead, (Int)( AI_DEAD ), ra3Of( AI_DEAD ), ra3Of( AI_DEAD ), nullptr, 0, nullptr, 0 },
};
/// 81E1A0 OffensiveStructureAIStateMachine (mode 5)
const SageFsm::StateDef OFFENSIVE_STRUCTURE_ROOT_ROWS[] =
{
	{ ra3Of( AI_IDLE ), "UnitAIIdleState", &makeIdle, (Int)( AI_IDLE ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), STRUCT_IDLE_CONDS, 4,
		nullptr, SageFsm::SF_IDLE },
	{ ra3Of( AI_BUSY ), "UnitAIIdleState", &makeIdle, (Int)( AI_BUSY ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, nullptr,
		SageFsm::SF_IDLE },
	{ RA3States::DO_SPECIAL_POWER, "UnitAIDoSpecialPowerState", &makeDoSpecialPower, (Int)AI_BUSY, 0, 0, nullptr, 0, nullptr, 0 },
	{ ra3Of( AI_DEAD ), "UnitAIDeadState", &makeDead, (Int)( AI_DEAD ), ra3Of( AI_DEAD ), ra3Of( AI_DEAD ), nullptr, 0, nullptr, 0 },
	{ ra3Of( AI_ATTACK_OBJECT ), "UnitAIAimFireAtObjectState", &makeAimFire, (Int)AI_ATTACK_OBJECT, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ),
		GARRISON_AIM_CONDS, 3, nullptr, SageFsm::SF_ATTACK },
	{ ra3Of( AI_FORCE_ATTACK_OBJECT ), "UnitAIAimForceFireAtObjectState", &makeAimFire, (Int)AI_FORCE_ATTACK_OBJECT, ra3Of( AI_IDLE ),
		ra3Of( AI_IDLE ), STRUCT_FORCE_AIM_CONDS, 3, nullptr, SageFsm::SF_ATTACK },
	{ ra3Of( AI_ATTACK_POSITION ), "UnitAIAimFireAtPositionState", &makeAimFire, (Int)AI_ATTACK_POSITION, ra3Of( AI_IDLE ),
		ra3Of( AI_IDLE ), nullptr, 0, nullptr, SageFsm::SF_ATTACK },
	{ RA3States::HOLD_GROUND, "UnitAIHoldGroundState", &makeHoldGround, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0,
		&HOLD_GROUND_MACHINE, 0 },
	{ RA3States::HOLD_FIRE, "UnitAIHoldFireState", &makeStanceIdle, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, nullptr,
		SageFsm::SF_IDLE },
};
SageFsm::StateDef s_structureRootRows[ sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) ];
SageFsm::MachineDef STRUCTURE_ROOT = { "RA3StructureRoot", 0, s_structureRootRows, ROOT_COUNT };
SageFsm::StateDef s_offensiveStructureRootRows[ sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) ];
SageFsm::MachineDef OFFENSIVE_STRUCTURE_ROOT = { "RA3OffensiveStructureRoot", 0, s_offensiveStructureRootRows, ROOT_COUNT };

/// (S-D) CSE_RA3_STRUCT_ROOT_OLD=1: modes 5 / 6 on ROOT's rows (and its name), as before
Bool structRootOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_STRUCT_ROOT_OLD") && CSE_LOGIC_ENV("CSE_RA3_STRUCT_ROOT_OLD")[0] == '1';
	return old;
}

/// (S-D) the two roots' rows, when the table is registered (as buildUnitRoot)
void buildStructureRoots()
{
	const Bool old = structRootOld();
	const SageFsm::StateDef *six = old ? ROOT_ROWS : STRUCTURE_ROOT_ROWS;
	const SageFsm::StateDef *five = old ? ROOT_ROWS : OFFENSIVE_STRUCTURE_ROOT_ROWS;
	STRUCTURE_ROOT.count = old ? ROOT_COUNT : (UnsignedShort)( sizeof(STRUCTURE_ROOT_ROWS) / sizeof(STRUCTURE_ROOT_ROWS[0]) );
	OFFENSIVE_STRUCTURE_ROOT.count = old ? ROOT_COUNT
		: (UnsignedShort)( sizeof(OFFENSIVE_STRUCTURE_ROOT_ROWS) / sizeof(OFFENSIVE_STRUCTURE_ROOT_ROWS[0]) );
	for ( UnsignedShort i = 0; i < STRUCTURE_ROOT.count; ++i )
		s_structureRootRows[i] = six[i];
	for ( UnsignedShort i = 0; i < OFFENSIVE_STRUCTURE_ROOT.count; ++i )
		s_offensiveStructureRootRows[i] = five[i];
	if ( old )
	{
		STRUCTURE_ROOT.name = ROOT.name;
		OFFENSIVE_STRUCTURE_ROOT.name = ROOT.name;
	}
}

/// CustomSageEngine (rules 4, M4 / SM-11) 810440 OreNodeStateMachine (mode 8; RA3FsmTable.inl: 2002 the default, its rows' order):
/// the ore mine's crane (RA3OreNodeState); 0 / 42 / 13 as the structures'
const SageFsm::StateDef ORE_NODE_ROOT_ROWS[] =
{
	{ 2002, "UnitAIWaitForMinerState", &makeOreNode, 0, 2003, 2004, nullptr, 0, nullptr, 0 },
	{ 2003, "UnitAIDeliverState", &makeOreNode, 1, 2004, ra3Of( AI_IDLE ), nullptr, 0, nullptr, 0 },
	{ 2004, "UnitAIMoveToExtractState", &makeOreNode, 2, 2000, ra3Of( AI_IDLE ), nullptr, 0, nullptr, 0 },
	{ 2000, "UnitAIExtractState", &makeOreNode, 3, 2001, 2001, nullptr, 0, nullptr, 0 },
	{ 2001, "UnitAIMoveToDeliverState", &makeOreNode, 4, 2002, 2002, nullptr, 0, nullptr, 0 },
	{ ra3Of( AI_IDLE ), "UnitAIIdleState", &makeIdle, (Int)( AI_IDLE ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, nullptr,
		SageFsm::SF_IDLE },
	{ ra3Of( AI_BUSY ), "UnitAIIdleState", &makeIdle, (Int)( AI_BUSY ), ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, nullptr,
		SageFsm::SF_IDLE },
	{ ra3Of( AI_DEAD ), "UnitAIDeadState", &makeDead, (Int)( AI_DEAD ), ra3Of( AI_DEAD ), ra3Of( AI_DEAD ), nullptr, 0, nullptr, 0 },
};
SageFsm::StateDef s_oreNodeRootRows[ sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) ];
SageFsm::MachineDef ORE_NODE_ROOT = { "RA3OreNodeRoot", 0, s_oreNodeRootRows, ROOT_COUNT };

/// (rules 4, M4) CSE_RA3_ORENODE_OLD=1: mode 8 on ROOT's rows (and its name), the dock's crane timeline (R6.1), as before
Bool oreNodeOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ORENODE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ORENODE_OLD")[0] == '1';
	return old;
}

/// (rules 4, M4) mode 8's rows, when the table is registered (as buildStructureRoots; at the game's start: the rules are
/// set by then). Not a rules-4 game (RA3Pathfinder::ra3Rules4Game: rules 3 with the state machines, m3f): ROOT's rows, as
/// before (orenode_smoke 11-21: the m3f replays moved with the mine's machine on)
void buildOreNodeRoot()
{
	const Bool old = oreNodeOld() || !RA3Pathfinder::ra3Rules4Game();
	const SageFsm::StateDef *rows = old ? ROOT_ROWS : ORE_NODE_ROOT_ROWS;
	ORE_NODE_ROOT.count = old ? ROOT_COUNT : (UnsignedShort)( sizeof(ORE_NODE_ROOT_ROWS) / sizeof(ORE_NODE_ROOT_ROWS[0]) );
	for ( UnsignedShort i = 0; i < ORE_NODE_ROOT.count; ++i )
		s_oreNodeRootRows[i] = rows[i];
	if ( old )
		ORE_NODE_ROOT.name = ROOT.name;
}

/// (F2 part 2) the miners' modes 9 / 10 (OreMinerStateMachine 80FD40, OreMinerOffensiveStateMachine 810170): their 1 is
/// UnitAIMoveToGoalState with 803CB0 too (their 7 goes to 999997, 9's 33 is a MoveToGoal: not the same rows, neutral).
/// (F11) the miners' modes take these rows with the loop's (s_oreMinerRoot, buildOreMinerRoot)
SageFsm::StateDef s_minerRootRows[ sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) ];
const SageFsm::MachineDef MINER_ROOT = { "RA3MinerRoot", 0, s_minerRootRows, ROOT_COUNT };

void buildUnitRoot()
{
	UNIT_ROOT.count = ROOT_COUNT;	// (F4: the rows Generals has no AIStateType for are added after, addUnitRootRow)
	for ( UnsignedShort i = 0; i < ROOT_COUNT; ++i )
	{
		s_unitRootRows[i] = ROOT_ROWS[i];
		for ( const SageFsm::StateDef &row : MODE7_ROWS )
			if ( row.id == ROOT_ROWS[i].id && !( attackOld() && ( row.make == &makeAttackObject || row.make == &makeAttackPosition ) ) )
				s_unitRootRows[i] = row;	// (F3: CSE_RA3_ATTACK_OLD=1, the attacks neutral)
		s_minerRootRows[i] = ROOT_ROWS[i].id == MODE7_ROWS[0].id ? MODE7_ROWS[0] : ROOT_ROWS[i];
	}
}

/// (F11) modes 9 / 10's root: the miner loop's rows first (2000 the default state, 80FD40's first row), then
/// MINER_ROOT's with 14 the native DeliverOre. CSE_RA3_MINER_OLD=1: MINER_ROOT's rows as they are (and unused: no
/// SageMachine at SITE_SUPPLY_TRUCK then); CSE_FSM_ONLY without 2000 (read by SageFsm::startGame, before the table is
/// registered): MINER_ROOT's rows too, so the miners are neutral (Generals' states, the brain) as F0's
SageFsm::StateDef s_oreMinerRows[ sizeof(ORE_MINER_ROWS) / sizeof(ORE_MINER_ROWS[0]) + sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) + RA3_ONLY_ROOTS ];
SageFsm::MachineDef s_oreMinerRoot = { "RA3MinerRoot", 0, s_oreMinerRows, 0 };
SageFsm::StateDef s_oreMinerOffensiveRows[ sizeof(ORE_MINER_ROWS) / sizeof(ORE_MINER_ROWS[0]) + sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) + RA3_ONLY_ROOTS ];
SageFsm::MachineDef s_oreMinerOffensiveRoot = { "RA3MinerOffensiveRoot", 0x810170, s_oreMinerOffensiveRows, 0 };

/// 55 AIMoveToAndCollectState in 810BD0, 810170 and 80FD40 (success 0, failure 0, no conditions, no child): RA3CollectState.cpp
const SageFsm::StateDef &collectRow()
{
	static const SageFsm::StateDef row =
	{
		RA3States::MOVE_TO_AND_COLLECT, "AIMoveToAndCollectState", &RA3Collect::makeState, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ),
		nullptr, 0, nullptr, 0
	};
	return row;
}

/// the rows taken from a root, for a save from before (SageFsm::droppedRow)
static std::list< std::pair<const SageFsm::MachineDef *, SageFsm::StateDef> > s_droppedRows;

/// 80FD40's 16 rows; 810170's 10 more, its 0 and its 33 a unit's (E1). Neither has a way along points (6: 76E3C0, from a player's points, 76E200;
/// 52: 76E4B0) nor giving way (26: 755CD0, from a gate, 71C400 and 77C090), and all three give the order all the
/// same: 609B20 leaves the miner without a state (A87DE0 finds the number itself or nothing, E2), 6039A0 gives failure each frame and 7A9870 does nothing about
/// it: idle (76C560) till its next order; the way it has it still drives to its end (E3: t22c 1021 and 1024, t22d-2 992, 995 and 996, given the empty
/// command 9, never went back to their ore). CSE_RA3_MINER_WAY_OLD=1: 6 and 26 are here, a unit's. Theirs differ from a unit's: 96 has no condition, 42 is UnitAIIdleState and 13 goes on to
/// itself. A script's way along waypoints (2 to 5: 76E020, 76E0D0 and theirs, for any unit, E1) leaves it without a state, till its next order
static Bool minerRootOf112() { return rootRowsOf112() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_MINER_ROOT_OLD") ); }
static void keepMinerRows( const SageFsm::MachineDef *root, SageFsm::StateDef *rows, UnsignedShort &count, Bool armed )
{
	if ( !minerRootOf112() )
		return;
	static const StateID BOTH[] = { 2000, 2002, 105, 2001, 2003, 14, 0, 42, 13, 1, 7, 54, 55, 96, 33, 38, 6, 26 };
	static const StateID ARMED[] = { 10, 9, 11, 93, 16, 79, 94, 95, 35, 34 };
	UnsignedShort kept = 0;
	Bool collects = FALSE;
	for ( UnsignedShort i = 0; i < count; ++i )
	{
		SageFsm::StateDef row = rows[i];
		if ( std::find( std::begin( BOTH ), std::end( BOTH ), row.id ) == std::end( BOTH ) &&
			!( armed && std::find( std::begin( ARMED ), std::end( ARMED ), row.id ) != std::end( ARMED ) ) ||
			( ( row.id == 6 || row.id == 26 ) && stateOf112( CSE_LOGIC_ENV("CSE_RA3_MINER_WAY_OLD") ) ) )
		{
			s_droppedRows.push_back( { root, row } );
			continue;
		}
		if ( row.id == RA3States::MOVE_TO_AND_COLLECT )
		{
			if ( collects )
				continue;
			collects = TRUE;
		}
		else if ( row.id == RA3States::DO_SPECIAL_POWER )
		{
			row.conds = nullptr;
			row.numConds = 0;
		}
		else if ( row.id == ra3Of( AI_BUSY ) )
			row = STRUCTURE_ROOT_ROWS[1];
		else if ( row.id == ra3Of( AI_DEAD ) )
			row.onSuccess = row.onFailure = row.id;
		rows[kept++] = row;
	}
	count = kept;
}

void buildOreMinerRoot()
{
	const Bool loop = !minerOld() && SageFsm::onlyNative( ORE_MINER_ROWS[0].id );
	UnsignedShort n = 0;
	if ( loop )
		for ( const SageFsm::StateDef &row : ORE_MINER_ROWS )
			s_oreMinerRows[n++] = row;
	// (F11 follow-up 2, IDA round 23 C 23.8.1, E1) the miners' 7 (AIFollowExitProductionPathState) ends in 999997, the
	// machine's reset to its default 2000, not in 0 (as mode 7's). CSE_RA3_MINER_RESET_OLD=1: 0, as before
	const Bool resetOld = CSE_LOGIC_ENV("CSE_RA3_MINER_RESET_OLD") && CSE_LOGIC_ENV("CSE_RA3_MINER_RESET_OLD")[0] == '1';
	const StateID minerStart = ORE_MINER_ROWS[0].id;
	for ( UnsignedShort i = 0; i < MINER_ROOT.count; ++i )
	{
		SageFsm::StateDef row = loop && MINER_ROOT.rows[i].id == DELIVER_ORE_ROW.id ? DELIVER_ORE_ROW : MINER_ROOT.rows[i];
		if ( loop && !rauAiFsmOld() )
		{
			if ( row.id == ra3Of( AI_IDLE ) )
			{
				row = STRUCTURE_ROOT_ROWS[0];	// 0: UnitAIIdleState without stance conds (80FD40)
			}
			else if ( row.id == ra3Of( AI_BUSY ) )
			{
				row = STRUCTURE_ROOT_ROWS[1];	// 42: UnitAIIdleState
			}
			else if ( row.id == ra3Of( AI_ATTACK_MOVE_TO ) )
			{
				row = MODE7_ROWS[0];	// 80FD40's 33 is UnitAIMoveToGoalState -> 0 / 0
				row.id = ra3Of( AI_ATTACK_MOVE_TO );
				row.param = (Int)AI_ATTACK_MOVE_TO;
			}
			else if ( row.id == ra3Of( AI_EXIT ) && !exitOld() )
			{
				for ( const SageFsm::StateDef &er : ENTER_EXIT_ROWS )
					if ( er.id == ra3Of( AI_EXIT ) )
						row = er;
				row.onSuccess = minerStart;
				row.onFailure = minerStart;
			}
		}
		// (80FD40, E1) the miner's 7 is mode 7's class, AIFollowExitProductionPathState (vtable C57A68: 802610 / 7F49B0 / 802690)
		if ( loop && sageAIStates112() && row.id == ra3Of( AI_FOLLOW_EXITPRODUCTION_PATH ) )
			for ( const SageFsm::StateDef &r7 : MODE7_ROWS )
				if ( r7.id == row.id )
					row = r7;
		if ( loop && !resetOld && row.id == ra3Of( AI_FOLLOW_EXITPRODUCTION_PATH ) )
		{
			row.onSuccess = SageFsm::RESET_MACHINE;
			row.onFailure = SageFsm::RESET_MACHINE;
		}
		s_oreMinerRows[n++] = row;
	}
	if ( loop && !rauAiFsmOld() )
	{
		if ( !enter54Old() )
		{
			SageFsm::StateDef r54 = ENTER54_ROW;
			if ( garrisonOld() )
				r54.onSuccess = ra3Of( AI_IDLE );
			s_oreMinerRows[n++] = r54;
		}
		if ( !specialPower96Old() )
		{
			SageFsm::StateDef r96 = DO_SPECIAL_POWER_ROW;
			r96.onSuccess = minerStart;
			r96.onFailure = minerStart;
			s_oreMinerRows[n++] = r96;
		}
	}
	if ( loop && rootRowsOf112() )
		for ( UnsignedShort i = 0; i < n; ++i )
			for ( const SageFsm::StateDef &r7 : MODE7_ROWS )
				if ( s_oreMinerRows[i].id == r7.id && s_oreMinerRows[i].make == &SageFsm::makeGenerals &&
					( r7.make == &makeFollowPath || r7.make == &makeFollowWaypointPath ) )
				{
					s_oreMinerRows[i] = r7;
					s_oreMinerRows[i].flags |= SageFsm::SF_WAS_GENERALS;
				}
	if ( loop )
		dropForeignRows( s_oreMinerRows, n );
	if ( loop && rootRowsOf112() )
		s_oreMinerRows[n++] = collectRow();
	if ( loop )
		keepMinerRows( &s_oreMinerRoot, s_oreMinerRows, n, FALSE );
	s_oreMinerRoot.count = n;

	// Mode 10: 810170 OreMinerOffensiveStateMachine (JapanMiner, JapanMiner_Naval): miner loop + UNIT_ROOT's combat/stance/guard/special-power rows
	if ( rauAiFsmOld() || !loop )
	{
		s_oreMinerOffensiveRoot = s_oreMinerRoot;
		return;
	}
	UnsignedShort m = 0;
	for ( const SageFsm::StateDef &row : ORE_MINER_ROWS )
		s_oreMinerOffensiveRows[m++] = row;
	for ( UnsignedShort i = 0; i < UNIT_ROOT.count; ++i )
	{
		SageFsm::StateDef row = s_unitRootRows[i].id == DELIVER_ORE_ROW.id ? DELIVER_ORE_ROW : s_unitRootRows[i];
		if ( !resetOld && row.id == ra3Of( AI_FOLLOW_EXITPRODUCTION_PATH ) )
		{
			row.onSuccess = SageFsm::RESET_MACHINE;
			row.onFailure = SageFsm::RESET_MACHINE;
		}
		else if ( row.id == RA3States::DO_SPECIAL_POWER || row.id == ra3Of( AI_EXIT ) )
		{
			row.onSuccess = minerStart;
			row.onFailure = minerStart;
		}
		s_oreMinerOffensiveRows[m++] = row;
	}
	// (810170, E1) 14 UnitAIDeliverOreState, which the unit's root has no more
	if ( std::none_of( s_oreMinerOffensiveRows, s_oreMinerOffensiveRows + m, []( const SageFsm::StateDef &row ) { return row.id == DELIVER_ORE_ROW.id; } ) )
		s_oreMinerOffensiveRows[m++] = DELIVER_ORE_ROW;
	if ( minerRootOf112() )
		s_oreMinerOffensiveRows[m++] = collectRow();
	keepMinerRows( &s_oreMinerOffensiveRoot, s_oreMinerOffensiveRows, m, TRUE );
	s_oreMinerOffensiveRoot.name = "RA3MinerOffensiveRoot";
	s_oreMinerOffensiveRoot.origCtor = 0x810170;
	s_oreMinerOffensiveRoot.rows = s_oreMinerOffensiveRows;
	s_oreMinerOffensiveRoot.count = m;
}

/// (F6) 15 / 38 / 28 native in UNIT_ROOT (modes 7 and 3), each unless its switch is on
void buildEnterExitRows()
{
	for ( const SageFsm::StateDef &row : ENTER_EXIT_ROWS )
	{
		if ( ( row.id == ra3Of( AI_ENTER ) && enterOld() ) || ( row.id == ra3Of( AI_EXIT ) && exitOld() ) ||
			( row.id == ra3Of( AI_MOVE_AND_EVACUATE ) && moveEvacuateOld() ) )
			continue;
		for ( UnsignedShort i = 0; i < ROOT_COUNT; ++i )
			if ( s_unitRootRows[i].id == row.id )
				s_unitRootRows[i] = row;
	}
}

/// (F4) a row of UNIT_ROOT by its number (false: it has none)
Bool setUnitRootRow( const SageFsm::StateDef &row )
{
	for ( UnsignedShort i = 0; i < UNIT_ROOT.count; ++i )
		if ( s_unitRootRows[i].id == row.id )
		{
			s_unitRootRows[i] = row;
			return true;
		}
	return false;
}

/// (F4) a row put into UNIT_ROOT: in place of the row of its number, else after the rows (a number Generals has no
/// AIStateType for: 59 (F4), 77 (F9))
void addUnitRootRow( const SageFsm::StateDef &row )
{
	if ( setUnitRootRow( row ) )
		return;
	DEBUG_ASSERTCRASH( UNIT_ROOT.count < ROOT_COUNT + RA3_ONLY_ROOTS, ( "UNIT_ROOT: no room for row %u", (unsigned)row.id ) );
	if ( UNIT_ROOT.count < ROOT_COUNT + RA3_ONLY_ROOTS )
		s_unitRootRows[UNIT_ROOT.count++] = row;
}

//-------------------------------------------------------------------------------------------------
/// the states of ROOT that 810BD0, 80F5F0, 81DEE0, 80EE50, 80F710, 810A10, 81CF70, 810B20, 81DE50, 80FD40 and 810170 have not (E1, E2: s_ra3Orig's rows) go from
/// Red Alert 3's roots. An order for one of them (14 for a unit that is no miner, 17, 18, 24, 31 ...) leaves it in no state (609B20, SageStateKernel::find:
/// it stands till its next order; CSE_RA3_NO_STATE_OLD=1: its root's first). CSE_RA3_ROOT_ROWS_OLD=1: Zero Hour's states there, as before
static Bool switchOn( const char *value ) { return value != nullptr && value[0] == '1'; }
static Bool isForeignRow( const SageFsm::StateDef &row )
{
	if ( row.make != &SageFsm::makeGenerals )
		return FALSE;
	const Bool oldIdle = switchOn( CSE_LOGIC_ENV("CSE_RA3_IDLE_STATE_OLD") );
	switch ( row.param )
	{
	case AI_WAIT: case AI_ATTACK_AND_FOLLOW_OBJECT: case AI_DOCK: case AI_WANDER: case AI_PANIC: case AI_GUARD_TUNNEL_NETWORK: case AI_MOVE_AND_TIGHTEN:
	case AI_MOVE_AND_EVACUATE_AND_EXIT: case AI_ATTACK_AREA: case AI_RAPPEL_INTO:
		return TRUE;
	// (what the old ways behind other switches still go to)
	case AI_HUNT:
		return !switchOn( CSE_LOGIC_ENV("CSE_RA3_HUNT_STATE_OLD") );
	case AI_PICK_UP_CRATE: case AI_MOVE_AWAY_FROM_REPULSORS: case AI_WANDER_IN_PLACE:
		return !oldIdle;
	case AI_GUARD_RETALIATE:
		return !oldIdle && !guardOld() && !stanceRootsOld() && !switchOn( CSE_LOGIC_ENV("CSE_RA3_RETALIATE_OLD") );
	case AI_EXIT_INSTANTLY:
		return !switchOn( CSE_LOGIC_ENV("CSE_RA3_EXIT_BELOW_OLD") );
	}
	return FALSE;
}
static void dropForeignRows( SageFsm::StateDef *rows, UnsignedShort &count )
{
	if ( rootRowsOf112() )
		count = (UnsignedShort)( std::remove_if( rows, rows + count, &isForeignRow ) - rows );
}

/// 30 UnitAIMoveToAndDeleteState (vtable C55440, E1: enter 7F6AF0, update 7F49B0, exit 7F73C0) and its child 803470: 1 UnitAIMoveToGoalState (803CB0) to the
/// machine's place, then 109 UnitAIDeleteState (C51080: enter 7EE8A0, the unit removed from the game, done; update 7EF2A0, done).
/// CSE_RA3_MOVE_DELETE30_OLD=1: Zero Hour's AIMoveAndDeleteState, as before
class RA3DeleteUnitState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DeleteUnitState, "RA3DeleteUnitState" )
public:
	RA3DeleteUnitState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		TheGameLogic->destroyObject( getMachineOwner() );
		return STATE_SUCCESS;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override { XferVersion cv = 1; XferVersion v = cv; xfer->xferVersion( &v, cv ); }
	virtual void loadPostProcess() override { }
};
RA3DeleteUnitState::~RA3DeleteUnitState() { }
class RA3MoveToAndDeleteState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoveToAndDeleteState, "RA3MoveToAndDeleteState" )
public:
	RA3MoveToAndDeleteState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return enterChild(); }
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override { releaseChild(); }
};
RA3MoveToAndDeleteState::~RA3MoveToAndDeleteState() { }
State *makeDeleteUnit( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3DeleteUnitState)( machine, def ); }
State *makeMoveToAndDelete( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3MoveToAndDeleteState)( machine, def ); }
const SageFsm::StateDef MOVE_TO_AND_DELETE_ROWS[] =
{
	{ 1,   "UnitAIMoveToGoalState", &makeMoveToGoal, 0, 109, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 109, "UnitAIDeleteState",     &makeDeleteUnit, 0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef MOVE_TO_AND_DELETE_MACHINE =
{
	"MoveToAndDeleteStateMachine", 0x803470, MOVE_TO_AND_DELETE_ROWS, (UnsignedShort)( sizeof(MOVE_TO_AND_DELETE_ROWS) / sizeof(MOVE_TO_AND_DELETE_ROWS[0]) )
};
const SageFsm::StateDef MOVE_TO_AND_DELETE_ROW =
	{ ra3Of( AI_MOVE_AND_DELETE ), "UnitAIMoveToAndDeleteState", &makeMoveToAndDelete, (Int)AI_MOVE_AND_DELETE, 0, 0, nullptr, 0, &MOVE_TO_AND_DELETE_MACHINE,
		SageFsm::SF_WAS_GENERALS };
static Bool moveDelete30On() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_MOVE_DELETE30_OLD") ); }

/// 22 UnitAIAttackSquadState (vtable C54A08, E1: enter 7F4BE0, update 7F49B0, exit 7F73C0) and its child 7F4AA0: 2000 UnitAIPickTargetFromSquadState (C519B8:
/// 837270, 6018F0), then 10 the attack on that one, and 2000 again however it ends; no more of them: its end. CSE_RA3_ATTACK_SQUAD_OLD=1: Zero Hour's
class RA3PickTargetFromSquadState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PickTargetFromSquadState, "RA3PickTargetFromSquadState" )
public:
	RA3PickTargetFromSquadState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		// (the child's +128: the root's vt+72)
		SageMachine *root = ai != nullptr ? dynamic_cast<SageMachine *>( ai->getRootStateMachine() ) : nullptr;
		Squad *squad = root != nullptr ? root->getGoalSquad() : nullptr;
		if ( squad == nullptr )
			return STATE_FAILURE;
		std::vector<Object *> them;		// (8351F0, 6FC4C0: those that can be selected, and no DRONE)
		for ( Object *one : squad->getLiveObjects() )
			if ( one != nullptr && ( one->isKindOf( KINDOF_ALWAYS_SELECTABLE ) || ( one->isSelectable() && !one->isKindOf( KINDOF_DRONE ) ) ) )
				them.push_back( one );
		const RA3TargetRecord *chooser = ai->ra3TargetRecord();
		Object *target = chooser != nullptr ? chooser->firstOf( them ) : nullptr;
		setAttackTarget( obj, target, FALSE );
		getMachine()->setGoalObject( target );
		return target != nullptr ? STATE_SUCCESS : STATE_FAILURE;
	}
	virtual StateReturnType update() override { return STATE_FAILURE; }
	virtual void onExit( StateExitType status ) override { }
};
RA3PickTargetFromSquadState::~RA3PickTargetFromSquadState() { }
class RA3UnitAttackSquadState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitAttackSquadState, "RA3UnitAttackSquadState" )
public:
	RA3UnitAttackSquadState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return enterChild(); }
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override { releaseChild(); }
protected:
	virtual void prepareChild( SageChildMachine *child ) override { }		// (only the squad is handed on)
};
RA3UnitAttackSquadState::~RA3UnitAttackSquadState() { }
State *makePickFromSquad( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3PickTargetFromSquadState)( machine, def ); }
State *makeAttackSquad( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3UnitAttackSquadState)( machine, def ); }
const SageFsm::StateDef ATTACK_SQUAD_ROWS[] =
{
	{ 2000, "UnitAIPickTargetFromSquadState", &makePickFromSquad, 0, 10, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 10,   "UnitAIAttackObjectState",        &makeAttackObject, (Int)AI_ATTACK_OBJECT, 2000, 2000, nullptr, 0, nullptr, SageFsm::SF_ATTACK },
};
const SageFsm::MachineDef ATTACK_SQUAD_MACHINE =
{
	"AttackSquadStateMachine", 0x7F4AA0, ATTACK_SQUAD_ROWS, (UnsignedShort)( sizeof(ATTACK_SQUAD_ROWS) / sizeof(ATTACK_SQUAD_ROWS[0]) )
};
const SageFsm::StateDef ATTACK_SQUAD_ROW =
	{ ra3Of( AI_ATTACK_SQUAD ), "UnitAIAttackSquadState", &makeAttackSquad, (Int)AI_ATTACK_SQUAD, 0, 0, nullptr, 0, &ATTACK_SQUAD_MACHINE,
		SageFsm::SF_WAS_GENERALS | SageFsm::SF_WAS_GENERALS_4 };
static Bool attackSquadOn() { return RA3TargetRecord::on() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_ATTACK_SQUAD_OLD") ); }

/// modes 7, 3 and 12: 22 and 30 its own, and none that 810BD0 has not
void buildRowsOf112()
{
	if ( moveDelete30On() )
		addUnitRootRow( MOVE_TO_AND_DELETE_ROW );
	if ( attackSquadOn() )
		addUnitRootRow( ATTACK_SQUAD_ROW );
	dropForeignRows( s_unitRootRows, UNIT_ROOT.count );
}

//-------------------------------------------------------------------------------------------------
// mode 0's 16 AIGuardState (vtable C534E8, E1: enter 7F1790, update 7F1830, exit 7F17F0) and the machine 827A90 makes by what is guarded: 4 AIGuardReturn
// (6 / 3; an object or an area 6 / 6), 6 AIGuardGoingIdle (1 / 1), 1 AIGuardIdle (2 / 3; 2 / 4), 2 AIGuardMoveToAttack, 3 AIAimFire (4 / 1), 5
// AIMoveToCover. Only a unit with a weapon goes to 2 (7F7E40, 821880: 6FB4C0), and to 5 one with a cover module (6FDB80): neither is one of Red Alert 3's
// objects with this machine, so 2 and 5 are not here, and 3 and 6 are what they are to them, a failure at once: both go on to 1. (A deploying AI's and a
// circling one's machine, vt+432 and vt+592: other modes'.)
//-------------------------------------------------------------------------------------------------
/// what an object or an area guarded is now; FALSE: neither (or gone)
static Bool guardedPlace( const AIUpdateInterface *ai, Coord3D *place, const Object **guarded )
{
	*guarded = ai->getGuardTargetType() == GUARDTARGET_OBJECT ? TheGameLogic->findObjectByID( ai->getGuardObject() ) : nullptr;
	if ( *guarded != nullptr )
		*place = *( *guarded )->getPosition();
	else if ( ai->getGuardTargetType() == GUARDTARGET_AREA && ai->getAreaToGuard() != nullptr )
		ai->getAreaToGuard()->getCenterPoint( place );
	else
		return FALSE;
	return TRUE;
}
static Bool guardsPoint( const AIUpdateInterface *ai )
{
	return ai->getGuardTargetType() != GUARDTARGET_OBJECT && ai->getGuardTargetType() != GUARDTARGET_AREA;
}

/// 4 AIGuardReturnState: a point's (C58610: 8278B0, 8152F0) and an object's or area's (C58678: 821C00, 821D40); both leave by 808370
class RA3PlainGuardReturnState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PlainGuardReturnState, "RA3PlainGuardReturnState" )
public:
	RA3PlainGuardReturnState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "AIGuardReturnState" ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		if ( guardsPoint( ai ) )
		{
			const Coord3D *to = ai->getGuardLocation(), *at = obj->getPosition();
			const Real dx = to->x - at->x, dy = to->y - at->y, dz = to->z - at->z;
			if ( dy * dy + dz * dz + dx * dx < 400.0f )
				return STATE_SUCCESS;
			m_goalPosition = *to;
		}
		else
		{
			const Object *guarded = nullptr;
			if ( !guardedPlace( ai, &m_goalPosition, &guarded ) )
				return STATE_SUCCESS;
		}
		if ( ai->isDoingGroundMovement() )
			RA3Pathfinder::get()->adjustGoalNearestRA3( obj, ai->getPathfindLocoProps(), &m_goalPosition );	// (691120)
		ai->destroyPath();
		getMachine()->setGoalPosition( &m_goalPosition );
		// (AI+120, the machine's +84) it ends facing as it did when it began to guard
		ai->setRA3FinalFacing( static_cast<const SageChildMachine *>( getMachine() )->getAngle() );
		setAdjustsDestination( true );
		return enter112();
	}
	virtual StateReturnType update() override
	{
		const AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( guardsPoint( ai ) )
		{
			if ( ai->getCurrentVictim() != nullptr )
				return STATE_FAILURE;
			return update112();
		}
		const Object *guarded = nullptr;
		if ( !guardedPlace( ai, &m_goalPosition, &guarded ) )
			return STATE_SUCCESS;
		getMachine()->setGoalPosition( &m_goalPosition );
		return update112();
	}
	virtual void onExit( StateExitType status ) override
	{
		exit112();
		if ( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( getMachineOwner() ) )
			ai->clearRA3FinalFacing();		// (the machine's own there: gone with it)
	}
};
RA3PlainGuardReturnState::~RA3PlainGuardReturnState() { }

/// 6 AIGuardGoingIdleState (C520A0: 7F7F90, 6018F0; no cover, -2) and 3 AIAimFireState (C52D68: 81B5B0, by 81B430 no weapon of its reaches the place, -2)
class RA3PlainGuardPassState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PlainGuardPassState, "RA3PlainGuardPassState" )
public:
	RA3PlainGuardPassState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return STATE_FAILURE; }
	virtual StateReturnType update() override { return STATE_FAILURE; }
	virtual void onExit( StateExitType status ) override { }
};
RA3PlainGuardPassState::~RA3PlainGuardPassState() { }

/// 1 AIGuardIdleState: a point's (C52038: 7EF930, 7F7E40) stays; an object's or area's (C55918: 8805C0, 821880) goes back to 4 while the object moves (its
/// speed over 0.1: 6DDA50), or when what it guards is more than 40 in x or in y from where it was at the last time
class RA3PlainGuardIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PlainGuardIdleState, "RA3PlainGuardIdleState" )
public:
	RA3PlainGuardIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { m_was.zero(); }
	virtual StateReturnType onEnter() override { return STATE_CONTINUE; }
	virtual StateReturnType update() override
	{
		const AIUpdateInterface *ai = getMachineOwner()->getAI();
		const Object *guarded = nullptr;
		Coord3D now;
		if ( guardsPoint( ai ) || !guardedPlace( ai, &now, &guarded ) )
			return STATE_CONTINUE;
		const RA3AIUpdateInterface *its = guarded != nullptr ? RA3AIUpdateInterface::of( guarded ) : nullptr;
		const RA3Locomotor *loco = its != nullptr ? its->getRA3CurLocomotor() : nullptr;
		// (6DDA50, E1: the speed it has now) CSE_RA3_GUARD_IDLE_SPEED_OLD=1, and the other games: its top speed, so all that can move at all did
		const Bool moving = loco != nullptr && ( stateOf112( CSE_LOGIC_ENV("CSE_RA3_GUARD_IDLE_SPEED_OLD") ) ? its->ra3LocomotorSpeedAbove( 0.1f )
			: RA3Push::arrivalSpeed( guarded ) > 0.1f );
		const Real dx = m_was.x - now.x, dy = m_was.y - now.y;
		if ( !moving && dx * dx <= 1600.0f && dy * dy <= 1600.0f )
			return STATE_CONTINUE;
		m_was = now;
		return STATE_FAILURE;
	}
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion cv = 1;
		XferVersion v = cv;
		xfer->xferVersion( &v, cv );
		xfer->xferCoord3D( &m_was );
	}
private:
	Coord3D m_was;		///< (+32)
};
RA3PlainGuardIdleState::~RA3PlainGuardIdleState() { }

State *makePlainGuardReturn( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3PlainGuardReturnState)( machine ); }
State *makePlainGuardPass( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3PlainGuardPassState)( machine, def ); }
State *makePlainGuardIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3PlainGuardIdleState)( machine, def ); }
const SageFsm::StateDef PLAIN_GUARD_ROWS[] =
{
	{ 4, "AIGuardReturnState",    &makePlainGuardReturn, 0, 6, 3, nullptr, 0, nullptr, 0 },
	{ 6, "AIGuardGoingIdleState", &makePlainGuardPass,   0, 1, 1, nullptr, 0, nullptr, 0 },
	{ 1, "AIGuardIdleState",      &makePlainGuardIdle,   0, 1, 4, nullptr, 0, nullptr, SageFsm::SF_IDLE },
	{ 3, "AIAimFireState",        &makePlainGuardPass,   0, 4, 1, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef PLAIN_GUARD_MACHINE =
{
	"AIGuardMachine", 0x827A90, PLAIN_GUARD_ROWS, (UnsignedShort)( sizeof(PLAIN_GUARD_ROWS) / sizeof(PLAIN_GUARD_ROWS[0]) )
};

class RA3PlainGuardState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PlainGuardState, "RA3PlainGuardState" )
public:
	RA3PlainGuardState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( getMachineOwner()->getAI()->getGuardTargetType() == GUARDTARGET_NONE )		// (7F1790: 6D94D0, then -2 all the same: idle)
			return STATE_FAILURE;
		return enterChild();
	}
	virtual StateReturnType update() override
	{
		if ( getChild() == nullptr )
			return STATE_FAILURE;
		getMachine()->lock( "AIGuardState::update" );		// (no order changes it meanwhile)
		const StateReturnType result = updateChild();
		getMachine()->unlock();
		return result;
	}
	virtual void onExit( StateExitType status ) override
	{
		releaseChild();
		// (7F17F0, E1: what is guarded stays as the order set it) CSE_RA3_PLAIN_GUARD_KIND_OLD=1: forgotten
		if ( !stateOf112( CSE_LOGIC_ENV("CSE_RA3_PLAIN_GUARD_KIND_OLD") ) )
			getMachineOwner()->getAI()->clearGuardTargetType();
	}
protected:
	virtual void prepareChild( SageChildMachine *child ) override
	{
		const Object *obj = getMachineOwner();
		child->setGoalPoint( obj->getPosition(), obj->getOrientation() );
	}
};
RA3PlainGuardState::~RA3PlainGuardState() { }
/// 77 AIGarrisonedState (vtable C52660, E1: enter 807AA0, update 807B60, exit 807B10) and its machine 7F8AD0: 0 AIGarrisonedIdleState (C52530: 7EFF60,
/// 816890), and 10 AIAimFireState at a target in front of its fire point (807950); no object with this root has a weapon, so 10 is not here
class RA3PlainGarrisonedIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PlainGarrisonedIdleState, "RA3PlainGarrisonedIdleState" )
public:
	RA3PlainGarrisonedIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_left( 0 ) { }
	virtual StateReturnType onEnter() override
	{
		m_left = GameLogicRandomValue( 2, 4 ) * LOGICFRAMES_PER_SECOND;
		RA3WeaponStatuses::set( getMachineOwner(), "FORCE_ATTACKING", FALSE );
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		const Object *container = outermostOf( obj );
		if ( container == nullptr )
			return STATE_CONTINUE;
		const Coord3D *at = obj->getPosition(), *from = container->getPosition();
		obj->setOrientation( DETMATH_atan2( at->y - from->y, at->x - from->x ) );
		if ( m_left > 0 && --m_left == 0 )		// (once)
			placeAnewIn( container, obj );
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion cv = 1;
		XferVersion v = cv;
		xfer->xferVersion( &v, cv );
		xfer->xferInt( &m_left );
	}
private:
	Int m_left;		///< (+32) frames till it goes to another fire point
};
RA3PlainGarrisonedIdleState::~RA3PlainGarrisonedIdleState() { }
class RA3PlainGarrisonedState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PlainGarrisonedState, "RA3PlainGarrisonedState" )
public:
	RA3PlainGarrisonedState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		getMachineOwner()->setModelConditionState( MODELCONDITION_INSIDE_GARRISON );
		return enterChild();
	}
	virtual StateReturnType update() override { return getChild() != nullptr ? updateChild() : STATE_FAILURE; }
	virtual void onExit( StateExitType status ) override
	{
		releaseChild();
		getMachineOwner()->clearModelConditionState( MODELCONDITION_INSIDE_GARRISON );
	}
};
RA3PlainGarrisonedState::~RA3PlainGarrisonedState() { }
State *makePlainGarrisonedIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3PlainGarrisonedIdleState)( machine, def ); }
State *makePlainGarrisoned( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3PlainGarrisonedState)( machine, def ); }
const SageFsm::StateDef PLAIN_GARRISONED_ROWS[] =
{
	{ 0, "AIGarrisonedIdleState", &makePlainGarrisonedIdle, 0, 0, 0, nullptr, 0, nullptr, SageFsm::SF_IDLE },
};
const SageFsm::MachineDef PLAIN_GARRISONED_MACHINE = { "GarrisonedStateMachine", 0x7F8AD0, PLAIN_GARRISONED_ROWS, 1 };
const SageFsm::StateDef PLAIN_GARRISONED_ROW =
	{ RA3States::GARRISONED, "AIGarrisonedState", &makePlainGarrisoned, -1, 0, 0, nullptr, 0, &PLAIN_GARRISONED_MACHINE, 0 };

State *makePlainGuard( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3PlainGuardState)( machine, def ); }

State *makeUnDeploy( StateMachine *machine, const SageFsm::StateDef &def ) { return CC3DeployStyleAIUpdate::makeUnDeployState( machine ); }

/// (816990) 54 of mode 0's root: once there it goes in, 15 (the original's by a command a frame later)
State *makePlainMoveAndEnter( StateMachine *machine, const SageFsm::StateDef & ) { return newInstance(SageAIMoveToAndEnterState)( machine ); }
const SageFsm::StateDef PLAIN_ENTER54_ROW =
	{ RA3States::MOVE_TO_GOAL_AND_ENTER, "AIMoveToPositionAndEnterState", &makePlainMoveAndEnter, -1, ra3Of( AI_ENTER ), ra3Of( AI_IDLE ), nullptr, 0, nullptr, 0 };

/// (816990) 19 and 20 of mode 0's root: 19 goes on to 20, all else idle. CSE_RA3_ANIMAL_OLD=1: without them
State *makeAwayPanic( StateMachine *machine, const SageFsm::StateDef & ) { return newInstance(SageAIMoveAwayPanicState)( machine ); }
State *makeFear( StateMachine *machine, const SageFsm::StateDef & ) { return newInstance(SageAIFearState)( machine ); }
const SageFsm::StateDef PLAIN_PANIC_ROWS[] =
{
	{ RA3States::MOVE_AWAY_PANIC, "AIMoveAwayPanicState", &makeAwayPanic, -1, RA3States::FEAR, ra3Of( AI_IDLE ), nullptr, 0, nullptr, 0 },
	{ RA3States::FEAR, "AIFearState", &makeFear, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, nullptr, 0 },
};

/// 81 in mode 0's root as in mode 7's, and 82 AIUnDeployState (Command & Conquer 3's 84: 59D2E0; Red Alert 3's 80D7B0). Its
/// success and failure 9999, the machine's end (no unit of Red Alert 3's is told to): here idle
void buildPlainRoot()
{
	std::copy( ROOT_ROWS, ROOT_ROWS + ROOT_COUNT, s_plainRootRows );
	// (816990, Red Alert 3's) 0 is AIIdleState, 26 AIMoveOutOfTheWayState; where 0's failure and 1's, 26's and 33's ends go, 76 AIGoingIdleState,
	// goes on to 0 for all but a unit with a stance or a cover (7FCEE0), and Red Alert 3's data has none in mode 0
	if ( plainStates112() )
		for ( UnsignedShort i = 0; i < ROOT_COUNT; ++i )
		{
			SageFsm::StateDef &row = s_plainRootRows[i];
			if ( row.id == ra3Of( AI_IDLE ) )
				row = { row.id, "AIIdleState", &makePlainIdle, (Int)AI_IDLE, row.id, row.id, nullptr, 0, nullptr, SageFsm::SF_IDLE };
			else if ( row.id == ra3Of( AI_GUARD ) && stateOf112( CSE_LOGIC_ENV("CSE_RA3_PLAIN_GUARD_OLD") ) )
				row = { row.id, "AIGuardState", &makePlainGuard, (Int)AI_GUARD, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, &PLAIN_GUARD_MACHINE,
					SageFsm::SF_WAS_GENERALS };
			else if ( row.id == ra3Of( AI_MOVE_OUT_OF_THE_WAY ) )
				row = { row.id, nullptr, &SageFsm::makeGenerals, (Int)AI_MOVE_OUT_OF_THE_WAY, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, nullptr, 0 };
		}
	s_plainRootRows[ROOT_COUNT] = COMBINED_ROW;
	s_plainRootRows[ROOT_COUNT + 1] =
		{ RA3States::UNDEPLOY, "AIUnDeployState", &makeUnDeploy, -1, ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, nullptr, 0 };
	PLAIN_ROOT.count = (UnsignedShort)( ROOT_COUNT + 2 );
	if ( plainStates112() && rootRowsOf112() )
		PLAIN_ROOT.count = (UnsignedShort)( std::remove_if( s_plainRootRows, s_plainRootRows + PLAIN_ROOT.count, []( const SageFsm::StateDef &row )
			{ return isForeignRow( row ) && ( row.param == AI_HUNT || row.param == AI_RAPPEL_INTO || row.param == AI_EXIT_INSTANTLY ); } ) - s_plainRootRows );
	// (816990) 15 goes to 77 when it is in
	if ( plainEnter112() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_PLAIN_GARRISONED_OLD") ) )
	{
		for ( UnsignedShort k = 0; k < PLAIN_ROOT.count; ++k )
			if ( s_plainRootRows[k].id == ra3Of( AI_ENTER ) )
				s_plainRootRows[k].onSuccess = RA3States::GARRISONED;
		s_plainRootRows[PLAIN_ROOT.count++] = PLAIN_GARRISONED_ROW;
	}
	if ( plainEnter112() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_PLAIN_ENTER54_OLD") ) )
		s_plainRootRows[PLAIN_ROOT.count++] = PLAIN_ENTER54_ROW;
	if ( plainStates112() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_ANIMAL_OLD") ) )
		for ( const SageFsm::StateDef &row : PLAIN_PANIC_ROWS )
			s_plainRootRows[PLAIN_ROOT.count++] = row;
	// (816990, E1: 96, to 76 and so to 0 either way, no condition) the PlayerSpellBook waits in it for its powers.
	// CSE_RA3_PLAIN_POWER96_OLD=1: none, it is busy (42)
	if ( plainStates112() && !specialPower96Old() && stateOf112( CSE_LOGIC_ENV("CSE_RA3_PLAIN_POWER96_OLD") ) )
		s_plainRootRows[PLAIN_ROOT.count++] = DO_SPECIAL_POWER_AIR_ROW;
}

/// (F4) 33 / 34 / 35 native and 59 added in UNIT_ROOT (modes 7 and 3), unless CSE_RA3_ATTACKMOVE_OLD=1
void buildAttackMoveRows()
{
	if ( attackMoveOld() )
		return;
	for ( const SageFsm::StateDef &row : ATTACK_MOVE_ROWS )
		addUnitRootRow( row );
}

/// (F5) 16 native and 79 added in UNIT_ROOT (modes 7 and 3), unless CSE_RA3_GUARD_OLD=1
void buildGuardRows()
{
	if ( guardOld() )
		return;
	for ( const SageFsm::StateDef &row : GUARD_ROWS )
		addUnitRootRow( row );
	if ( Sage::isUprisingData() )
		addUnitRootRow( RAU_GUARD_OBJECT_ROOT );
}

/// (F9) root 15's 7F2430 as the original has it: -> 77 (F6's insideGoal)
const SageFsm::CondDef ENTER_ROOT_CONDS_77[] = { { &insideGoal, RA3States::GARRISONED, 0, "inside goal" } };

/// (06b) 37 UnitAIRotateToAngleState as mode 7's root (vtable C51A90; success and failure 0, no condition: 810BD0, 80F5F0, 81DEE0).
/// Both orders to face something come here (7219D0 an object, 721A50 a point, E1), the angle taken once, as the order is given:
/// atan2 of the owner's place less the target's, less pi (the machine's +84). The enter (7F73E0) and the update (7EF130) are 7EF080's
/// step: within pi / 20 the facing is set and it is done. The cleanup (7EF140): the locomotor's goal none if it is still an angle.
/// Our orders have two numbers for it (AI_FACE_OBJECT 36, AI_FACE_POSITION 37); the angle is taken at the enter, which the order calls.
/// CSE_RA3_FACE_ANGLE_OLD=1: Generals' AIFaceState (mode 0's class, 7F1D40 / 830B40): it follows its target, within 2 degrees
class RA3FaceAngleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FaceAngleState, "RA3FaceAngleState" )
public:
	RA3FaceAngleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_angle( 0.0f ) { }
	virtual StateReturnType onEnter() override
	{
		const Object *obj = getMachineOwner();
		const Object *target = getMachineGoalObject();
		if ( getDef().param == (Int)AI_FACE_OBJECT && target == nullptr )
			return STATE_FAILURE;
		const Coord3D *at = getDef().param == (Int)AI_FACE_OBJECT ? target->getPosition() : getMachineGoalPosition();
		m_angle = DETMATH_atan2f( obj->getPosition()->y - at->y, obj->getPosition()->x - at->x ) - PI;
		return rotateStepTo( getMachineOwner(), m_angle );
	}
	virtual StateReturnType update() override { return rotateStepTo( getMachineOwner(), m_angle ); }
	virtual void onExit( StateExitType status ) override
	{
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( ai && ai->isLocomotorGoalAngle() )
			ai->setLocomotorGoalNone();
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	/** Xfer Method
		* Version Info
		* 1: Initial version: the angle
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferReal( &m_angle );
	}
	virtual void loadPostProcess() override { }
private:
	Real m_angle;		///< the root machine's +84 there
};
RA3FaceAngleState::~RA3FaceAngleState() { }

State *makeFaceAngle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3FaceAngleState)( machine, def ); }
const SageFsm::StateDef FACE_ROWS[] =
{
	{ ra3Of( AI_FACE_OBJECT ),   "UnitAIRotateToAngleState", &makeFaceAngle, (Int)AI_FACE_OBJECT, 0, 0, nullptr, 0, nullptr, 0 },
	{ ra3Of( AI_FACE_POSITION ), "UnitAIRotateToAngleState", &makeFaceAngle, (Int)AI_FACE_POSITION, 0, 0, nullptr, 0, nullptr, 0 },
};
void buildFaceRows()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FACE_ANGLE_OLD");
	if ( !sageAIStates112() || ( old != nullptr && old[0] == '1' ) )
		return;
	for ( const SageFsm::StateDef &row : FACE_ROWS )
		addUnitRootRow( row );
}

/// (F8) 93 / 94 / 95 added in UNIT_ROOT (modes 7 and 3), unless CSE_RA3_STANCE_ROOTS_OLD=1
void buildStanceRows()
{
	if ( stanceRootsOld() )
		return;
	for ( const SageFsm::StateDef &row : STANCE_ROWS )
		addUnitRootRow( row );
}

/// (F9) 77 added in UNIT_ROOT (modes 7 and 3) and a native 15's success and 7F2430 to it, unless CSE_RA3_GARRISON_OLD=1
//-------------------------------------------------------------------------------------------------
// (rules 4, round 24 D 24.9 (c); dg24 E1: 7F54F0, 7EE9A0, 7F55A0, 811490 / 837850 / 827510, root_callbacks.tsv 81DEE0)
// mode 12 DisguiseWhenIdleAIStateMachine (the Mirage tank): the unit's root (810BD0's rows, UNIT_ROOT; 81DEE0's own
// rows are replacements only) with the stance roots' Disguise versions: 93 UnitAIDisguiseAggressiveState (child 811490:
// 8016A0 with its 0 replaced), 16 / 79 UnitAIDisguiseGuardPositionState (837850: 8370C0 with its 0 replaced), 94
// UnitAIDisguiseHoldGroundState (827510: 820760 with its 0 replaced), 95 UnitAIDisguiseHoldFireState (7F55A0 itself).
// The 0 they get: UnitAIDisguiseWhenIdleState (C54C38), child 7F55A0 DisguiseWhenIdleStateMachine: 0 TimedIdle 15
// updates -> 2000 UnitAIDisguiseState, which each frame disguises the unit as a prop while its power may be used and
// takes the disguise off when not (7F54F0); leaving 2000 takes it off (7EE9A0). The replaced 0's conditions (round 25 D
// (d), E1): Aggressive's and GuardPosition's own (7FDBF0), HoldGround's replaced by that one too (d1, buildDisguiseRoot);
// 95's 7053A0: ra3TargetAcquire (d3); 79 is entered as 16 (makeGuard: 7F62C0, the guard point where it stands; d2,
// checked).
// CSE_RA3_DISGUISE_FSM_OLD=1: mode 12 on ROOT, the module's own AutoDelay (as before)
Bool disguiseFsmOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_DISGUISE_FSM_OLD") && CSE_LOGIC_ENV("CSE_RA3_DISGUISE_FSM_OLD")[0] == '1';
	return old;
}

/// 2000 UnitAIDisguiseState (C51150; enter = update 7F54F0 through 802170, cleanup 7EE9A0)
class RA3DisguiseState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DisguiseState, "RA3DisguiseState" )
public:
	RA3DisguiseState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override { return step(); }
	virtual StateReturnType update() override { return step(); }
	virtual void onExit( StateExitType status ) override
	{
		if ( RA3SpecialDisguiseUpdate *m = RA3SpecialDisguiseUpdate::of( getMachineOwner() ) )
			m->ra3Undisguise();
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
private:
	/// 7F54F0: disguised and not usable -> off (753BB0); not disguised and usable -> on (vt+0x6C, 7CA0D0); never done
	StateReturnType step()
	{
		RA3SpecialDisguiseUpdate *m = RA3SpecialDisguiseUpdate::of( getMachineOwner() );
		if ( m == nullptr )
			return STATE_CONTINUE;
		const Bool disguised = m->ra3PropDisguised();
		const Bool usable = m->ra3PropUsable();
		if ( disguised && !usable )
			m->ra3Undisguise();
		else if ( !disguised && usable )
			m->ra3DisguiseAsProp();
		return STATE_CONTINUE;
	}
};
RA3DisguiseState::~RA3DisguiseState() { }

/// UnitAIDisguiseWhenIdleState (C54C38) and 95 UnitAIDisguiseHoldFireState (C56E78; enter 7FF3B0: 7053A0(owner, 0, 1),
/// then the child): the child 7F55A0 (the row's); the cleanup: the child goes (2000 takes the disguise off)
class RA3DisguiseWhenIdleState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DisguiseWhenIdleState, "RA3DisguiseWhenIdleState" )
public:
	RA3DisguiseWhenIdleState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( getDef().id == RA3States::HOLD_FIRE )
		{
			ra3TargetAcquire( getMachineOwner(), FALSE, TRUE );	// (r25 D (d) d3: 7FF3B0's 7053A0(owner, 0, 1))
			standHere( getMachineOwner() );
		}
		return enterChild();
	}
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override { releaseChild(); }
};
RA3DisguiseWhenIdleState::~RA3DisguiseWhenIdleState() { }

State *makeDisguise( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3DisguiseState)( machine, def ); }
State *makeDisguiseWhenIdle( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3DisguiseWhenIdleState)( machine, def ); }

/// 7F55A0 DisguiseWhenIdleStateMachine (dg24 E1): 0 UnitAITimedIdleState (15 updates; 2000 / 0), 2000 (0 / 0)
const SageFsm::StateDef DISGUISE_IDLE_ROWS[] =
{
	{ 0,    "UnitAITimedIdleState", &makeTimedIdle, 15, 2000, 0, nullptr, 0, nullptr, SageFsm::SF_IDLE },
	{ 2000, "UnitAIDisguiseState",  &makeDisguise,  0,  0,    0, nullptr, 0, nullptr, SageFsm::SF_IDLE },
};
const SageFsm::MachineDef DISGUISE_IDLE_MACHINE =
{
	"DisguiseWhenIdleStateMachine", 0x7F55A0, DISGUISE_IDLE_ROWS, (UnsignedShort)( sizeof(DISGUISE_IDLE_ROWS) / sizeof(DISGUISE_IDLE_ROWS[0]) )
};

/// the Disguise stance children: the stance's own child with its 0 UnitAIDisguiseWhenIdleState (child 7F55A0)
SageFsm::StateDef s_dgAggressiveRows[ sizeof(AGGRESSIVE_ROWS) / sizeof(AGGRESSIVE_ROWS[0]) ];
SageFsm::StateDef s_dgGuardRows[ sizeof(GUARD_POSITION_ROWS) / sizeof(GUARD_POSITION_ROWS[0]) ];
SageFsm::StateDef s_dgHoldRows[ sizeof(HOLD_GROUND_ROWS) / sizeof(HOLD_GROUND_ROWS[0]) ];
SageFsm::MachineDef s_dgAggressive = { "DisguiseAggressiveStateMachine", 0x811490, s_dgAggressiveRows, 0 };
SageFsm::MachineDef s_dgGuard = { "DisguiseGuardPositionStateMachine", 0x837850, s_dgGuardRows, 0 };
SageFsm::MachineDef s_dgHold = { "DisguiseHoldGroundStateMachine", 0x827510, s_dgHoldRows, 0 };
SageFsm::StateDef s_disguiseRows[ sizeof(s_unitRootRows) / sizeof(s_unitRootRows[0]) ];
SageFsm::MachineDef s_disguiseRoot = { "RA3Root", 0, nullptr, 0 };

void disguiseChild( SageFsm::MachineDef &out, SageFsm::StateDef *rows, const SageFsm::MachineDef &in )
{
	for ( UnsignedShort i = 0; i < in.count; ++i )
	{
		rows[i] = in.rows[i];
		if ( rows[i].id == 0 )
		{
			rows[i].origClass = "UnitAIDisguiseWhenIdleState";
			rows[i].make = &makeDisguiseWhenIdle;
			rows[i].child = &DISGUISE_IDLE_MACHINE;
		}
	}
	out.count = in.count;
}

/// (round 24 D (c)) mode 12's root, after UNIT_ROOT is complete; CSE_RA3_DISGUISE_FSM_OLD=1: ROOT
void buildDisguiseRoot()
{
	if ( disguiseFsmOld() )
	{
		s_disguiseRoot = ROOT;
		return;
	}
	disguiseChild( s_dgAggressive, s_dgAggressiveRows, AGGRESSIVE_MACHINE );
	disguiseChild( s_dgGuard, s_dgGuardRows, GUARD_POSITION_MACHINE );
	disguiseChild( s_dgHold, s_dgHoldRows, HOLD_GROUND_MACHINE );
	// (rules 4, round 25 D (d) d1, E1: 827510) DisguiseHoldGround's 0 takes Aggressive's / GuardPosition's 0 condition (7FDBF0:
	// a victim found -> 10), not HoldGround's 820700 (also busy or in reach): a Mirage tank on HOLD_GROUND leaves its 0 (and
	// so does not disguise) as soon as it sees an enemy. CSE_RA3_DISGUISE_HOLD_COND_OLD=1: HoldGround's, as before
	if ( !( CSE_LOGIC_ENV("CSE_RA3_DISGUISE_HOLD_COND_OLD") && CSE_LOGIC_ENV("CSE_RA3_DISGUISE_HOLD_COND_OLD")[0] == '1' ) )
		for ( UnsignedShort i = 0; i < s_dgHold.count; ++i )
			if ( s_dgHoldRows[i].id == 0 )
			{
				s_dgHoldRows[i].conds = GUARD_WAIT_CONDS;
				s_dgHoldRows[i].numConds = 1;
			}
	for ( UnsignedShort i = 0; i < UNIT_ROOT.count; ++i )
	{
		SageFsm::StateDef row = s_unitRootRows[i];
		if ( row.id == RA3States::AGGRESSIVE && row.child == &AGGRESSIVE_MACHINE )
		{
			row.origClass = "UnitAIDisguiseAggressiveState";
			row.child = &s_dgAggressive;
		}
		else if ( ( row.id == RA3States::GUARD || row.id == RA3States::GUARD_AREA ) && row.make == &makeGuard )
		{
			row.origClass = "UnitAIDisguiseGuardPositionState";
			row.child = &s_dgGuard;
		}
		else if ( row.id == RA3States::HOLD_GROUND && row.child == &HOLD_GROUND_MACHINE )
		{
			row.origClass = "UnitAIDisguiseHoldGroundState";
			row.child = &s_dgHold;
		}
		else if ( row.id == RA3States::HOLD_FIRE && row.make == &makeStanceIdle )
		{
			row.origClass = "UnitAIDisguiseHoldFireState";
			row.make = &makeDisguiseWhenIdle;
			row.child = &DISGUISE_IDLE_MACHINE;
		}
		s_disguiseRows[i] = row;
	}
	s_disguiseRoot.name = "RA3DisguiseRoot";
	s_disguiseRoot.origCtor = 0;
	s_disguiseRoot.rows = s_disguiseRows;
	s_disguiseRoot.count = UNIT_ROOT.count;
}

//-------------------------------------------------------------------------------------------------
/** 107 UnitAIParachuteToGroundState (8041A0, 7F7010) and its machine 7EEE80 (E1): 2000 UnitAIFreeFallState (7EE060, 7F41C0) falls 5 a frame for a
	quarter of a second, 2001 UnitAIDriftState (801480, 7F40D0, 7EE000) comes down at ParachuteDriftSpeed. Its locomotor is not run meanwhile
	(7A9870 asks this state, E2: RA3AIUpdateInterface::ra3UnderChute). Who starts it: a curve's end (RA3PhysicsBehavior::ra3SetUnderChute).
	In a campaign (4D5400) it drifts at 2, whatever the data say; down, its player's ParachuteOCL is made where it is (6FDFC0).
	CSE_RA3_CHUTE_STATE_OLD=1: no such state */
enum { CHUTE_ROOT = 1, CHUTE_FREE_FALL, CHUTE_DRIFT };
class RA3ChuteState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ChuteState, "RA3ChuteState" )
public:
	/// (C55680's +44: 7A8B70, E2) it is busy, and AIBusyState (42) is the one other that is. CSE_RA3_WAIT_IDLE_OLD=1: it is not
	virtual Bool isBusy() const override;
	RA3ChuteState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *me = getMachineOwner();
		switch ( getDef().param )
		{
			case CHUTE_ROOT:
				me->clearModelConditionState( MODELCONDITION_LAUNCHED );
				heldBack( me, TRUE );
				return enterChild();
			case CHUTE_FREE_FALL:
				m_until = TheGameLogic->getFrame() + (UnsignedInt)( (Real)LOGICFRAMES_PER_SECOND * 0.25f );
				return STATE_CONTINUE;
			default:
				me->setModelConditionState( MODELCONDITION_PARACHUTING );
				return STATE_CONTINUE;
		}
	}
	virtual StateReturnType update() override
	{
		if ( getDef().param == CHUTE_ROOT )
			return updateChild();
		Object *me = getMachineOwner();
		Coord3D at = *me->getPosition();
		if ( getDef().param == CHUTE_FREE_FALL )
		{
			// (5C64C0, E1: the height of the layer it is over, a bridge's too) CSE_RA3_CHUTE_FALL_LAYER_OLD=1: the ground's
			const Real under = stateOf112( CSE_LOGIC_ENV("CSE_RA3_CHUTE_FALL_LAYER_OLD") ) ?
				TheTerrainLogic->getLayerHeight( at.x, at.y, TheTerrainLogic->getHighestLayerForDestination( &at ) ) :
				TheTerrainLogic->getGroundHeight( at.x, at.y );
			at.z -= 5.0f;
			if ( under >= at.z )
				return STATE_FAILURE;
			me->setPosition( &at );
			return TheGameLogic->getFrame() < m_until ? STATE_CONTINUE : STATE_SUCCESS;
		}
		const Real surface = surfaceUnder( at );
		at.z -= TheGameLogic->getGameMode() == GAME_SINGLE_PLAYER ? 2.0f : SageUnitAISettings::get().m_parachuteDriftSpeed;
		if ( surface < at.z )
		{
			me->setPosition( &at );
			return STATE_CONTINUE;
		}
		const Player *player = me->getControllingPlayer();
		const RA3PlayerTemplate *side = player != nullptr && player->getPlayerTemplate() != nullptr && TheRA3PlayerTemplateStore != nullptr ?
			TheRA3PlayerTemplateStore->findPlayerTemplateByKey( player->getPlayerTemplate()->getNameKey() ) : nullptr;
		if ( side != nullptr && !side->getParachuteOCL().isEmpty() && TheRA3ObjectCreationListStore != nullptr )
			if ( const RA3ObjectCreationList *chute = TheRA3ObjectCreationListStore->findObjectCreationList( side->getParachuteOCL() ) )
				RA3ObjectCreationList::create( chute, me, (const Object *)nullptr );
		me->setLayer( TheTerrainLogic->getHighestLayerForDestination( me->getPosition() ) );
		return STATE_SUCCESS;
	}
	virtual void onExit( StateExitType status ) override
	{
		Object *me = getMachineOwner();
		const UnsignedInt now = TheGameLogic->getFrame();
		if ( getDef().param == CHUTE_ROOT )
		{
			RA3WeaponStatuses::setTimedCondition( me, MODELCONDITION_PARACHUTING, now + 1 );
			heldBack( me, FALSE );
			releaseChild();
		}
		else if ( getDef().param == CHUTE_DRIFT )
		{
			static const Int landed = ModelConditionFlags::getSingleBitFromName( "PARACHUTE_LAND" );
			if ( landed >= 0 )
				RA3WeaponStatuses::setTimedCondition( me, landed,
					now + (UnsignedInt)( SageUnitAISettings::get().m_parachuteLandTime * (Real)LOGICFRAMES_PER_SECOND ) );
		}
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	/** Xfer Method
		* Version Info
		* 1: Initial version: SageState's (the child), the frame its free fall ends
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		SageState::xfer( xfer );
		xfer->xferUnsignedInt( &m_until );
	}
private:
	/// what it may not do on its way: be told anything, shoot. The engine's bits too, where it has them: their readers ask those alone
	static void heldBack( Object *me, Bool on )
	{
		RA3WeaponStatuses::setByData( me, "PARACHUTING", on );
		RA3WeaponStatuses::set( me, "IGNORE_AI_COMMAND", on );
		RA3WeaponStatuses::setByData( me, "NO_ATTACK", on );
	}
	/// 7F4030: the layer's it is over; on the ground the water's, where there is any
	static Real surfaceUnder( const Coord3D &at )
	{
		const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination( &at );
		if ( layer != LAYER_GROUND )
			return TheTerrainLogic->getLayerHeight( at.x, at.y, layer );
		Real water = 0.0f;
		return TheTerrainLogic->isUnderwater( at.x, at.y, &water ) ? water : TheTerrainLogic->getGroundHeight( at.x, at.y );
	}
	UnsignedInt m_until = 0;
};
RA3ChuteState::~RA3ChuteState() { }
Bool RA3ChuteState::isBusy() const { return ( getDef().param == CHUTE_ROOT && stateOf112( CSE_LOGIC_ENV("CSE_RA3_WAIT_IDLE_OLD") ) ) || SageState::isBusy(); }
State *makeChute( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3ChuteState)( machine, def ); }
const SageFsm::StateDef CHUTE_ROWS[] =
{
	{ 2000, "UnitAIFreeFallState", &makeChute, CHUTE_FREE_FALL, 2001, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 2001, "UnitAIDriftState", &makeChute, CHUTE_DRIFT, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef CHUTE_MACHINE = { "ParachuteToGroundStateMachine", 0x7EEE80, CHUTE_ROWS, 2 };
const SageFsm::StateDef CHUTE_ROW = { RA3States::PARACHUTE_TO_GROUND, "UnitAIParachuteToGroundState", &makeChute, CHUTE_ROOT, ra3Of( AI_IDLE ),
	ra3Of( AI_IDLE ), nullptr, 0, &CHUTE_MACHINE, 0 };
void buildChuteRow()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CHUTE_STATE_OLD");
	if ( !( old != nullptr && old[0] == '1' ) )
		addUnitRootRow( CHUTE_ROW );
}

void buildGarrisonRows()
{
	if ( garrisonOld() )
		return;
	addUnitRootRow( GARRISON_ROW );
	for ( UnsignedShort i = 0; i < UNIT_ROOT.count; ++i )
		if ( s_unitRootRows[i].id == ra3Of( AI_ENTER ) && s_unitRootRows[i].make == &makeEnterGoal )
		{
			s_unitRootRows[i].onSuccess = RA3States::GARRISONED;
			s_unitRootRows[i].conds = ENTER_ROOT_CONDS_77;
		}
}

/// (S-C1) 54 added in UNIT_ROOT (modes 7 and 3; 12 through buildDisguiseRoot), unless CSE_RA3_ENTER54_OLD=1; its success
/// 77 (0 with CSE_RA3_GARRISON_OLD=1, as 15's)
void buildEnter54Rows()
{
	if ( enter54Old() )
		return;
	SageFsm::StateDef row = ENTER54_ROW;
	if ( garrisonOld() )
		row.onSuccess = ra3Of( AI_IDLE );
	addUnitRootRow( row );
}

/// 54 UnitAIReturnForLandingState (vtable C54378, E1: enter 81EE40, update 7F49B0, exit 7F38B0; 0 / 8, 7F2570 -> 1). The airfield (81ED60): its goal if it takes
/// it, the one it was at last, else the nearest that does (RA3JetAIUpdate::ra3Airfield); none: failure, 8 waits five seconds and 54 again. Its machine
/// (812C30: 812610 or 812990, see the head of this part) has the airfield and its place, and is run once at once.
/// CSE_RA3_LANDING_FIRST_STEP_OLD=1: from the next frame on. (1.12's own mistake, E1: a helicopter that is there already has its machine done as
/// it begins, 7F4C20; the step then has no state, which is a failure: it goes from 8 to 54 and back till its next order)
Bool landingByPad()
{
	const Bool on = CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_LANDING_PAD") && CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_LANDING_PAD")[0] == '1';
	return on;
}
/// (F10 S1, IDA round 23 B) CSE_RA3_AIRCRAFT_S1_MODE_OLD=1: 54's child by the mode (as prepared before round 23)
Bool landingByModeOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_S1_MODE_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIRCRAFT_S1_MODE_OLD")[0] == '1';
	return old;
}
/// (7F38B0, 718300, E1) what the unit's ReturnToProducerSpecialPower gave it (its data's +16; the Apollo, the Vindicator and the MiG: 125 % speed for 30
/// seconds) goes with 54, however that ends: one layer. CSE_RA3_RETURN_POWER_ENDS_OLD=1: it lasts its time, on the ground and up again
static void returnPowerOver( Object *obj )
{
	if ( !stateOf112( CSE_LOGIC_ENV("CSE_RA3_RETURN_POWER_ENDS_OLD") ) )
		return;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m != nullptr; ++m )
		if ( const RA3ReturnToProducerSpecialPower *power = dynamic_cast<const RA3ReturnToProducerSpecialPower *>( *m ) )
		{
			SageAttributeModifierPool *pool = SageAttributeModifierPool::of( obj );
			if ( pool != nullptr && power->getGivenModifier().isNotEmpty() )
				pool->remove( power->getGivenModifier() );
			return;
		}
}
class RA3ReturnForLandingState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ReturnForLandingState, "RA3ReturnForLandingState" )
public:
	RA3ReturnForLandingState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ), m_landHere( FALSE ) { }
	virtual StateReturnType onEnter() override
	{
		m_landHere = FALSE;
		Object *obj = getMachineOwner();
		RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( obj->getAI( ) );
		Object *field = jet ? jet->ra3Airfield( getMachineGoalObject() ) : nullptr;
		if ( field == nullptr )
			return STATE_FAILURE;
		Coord3D at = *field->getPosition();
		// (rules 4, PD-2; IDA round 38 B and round 26 D 26.4.5, E1: 81EE40 / 81ED60 reserve no pad, the goal the airfield's
		// place; 1020's 763790 reserves) with the landing queue on (RA3JetAIUpdate::ra3LandingQueueOn) none reserved here, but
		// at a helipad (its landing place, as before)
		if ( !RA3JetAIUpdate::ra3LandingQueueOn() || obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
			jet->ra3PadPosition( &at );
		getMachine()->setGoalObject( field );
		getMachine()->setGoalPosition( &at );
		const StateReturnType begun = enterChild();
		return stateOf112( CSE_LOGIC_ENV("CSE_RA3_LANDING_FIRST_STEP_OLD") ) ? update() : begun;
	}
	virtual StateReturnType update() override
	{
		const StateReturnType result = updateChild();
		const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( getMachineOwner( )->getAI() );
		// (80EE50's 54: 0 / 8 and 7F2570 -> 1, nothing else; 8004B0 is done at once for KindOf 72; E1) one without a parking place of its own is
		// there once 812610 is and idles in the air. CSE_RA3_HELI_PADLAND_OLD=1: it lands by the airfield (S7), as before
		if ( result == STATE_SUCCESS && getChild() && getChild()->getDef() == &JET_MOVE_TO_GOAL_MACHINE && heliMode() && jet
			&& !RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_HELI_PADLAND_OLD") ) && jet->ra3HasPad() )
		{
			m_landHere = TRUE;
			return STATE_CONTINUE;
		}
		return result;
	}
	virtual void onExit( StateExitType status ) override
	{
		// (rules 4, R38-11 (2): 7F38B0, whatever the exit's type; CSE_RA3_PAD_KEPT_OLD=1: none of it) its pad let go as it
		// leaves 54; not when it goes on to the root's own landing rows (S7: 1013 ..., that pad still its target)
		if ( !m_landHere && padKeptNew() )
		{
			Object *obj = getMachineOwner();
			RA3WeaponStatuses::set( obj, "CLEARED_FOR_LANDING", FALSE );
			// (rules 4, PD-2: 7F38B0 -> 74C5F0, E1) out of its airfield's landing queue (RA3JetAIUpdate::ra3LandingQueueOn)
			if ( RA3JetAIUpdate::ra3LandingQueueOn() )
				if ( RA3JetAIUpdate *queued = RA3JetAIUpdate::fromAI( obj->getAI( ) ) )
					queued->ra3LeaveLandingQueue();
			if ( RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( obj->getAI( ) ) )
				jet->ra3ReleasePad();
		}
		returnPowerOver( getMachineOwner() );
		releaseChild();
	}
	virtual const SageFsm::MachineDef *childDef() override
	{
		const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI( getMachineOwner( )->getAI() );
		const Bool landing = landingByPad() ? ( jet != nullptr && jet->ra3HasPad() )
			: landingByModeOld() ? !heliMode() : !getMachineOwner()->isKindOf( KINDOF_PRODUCED_AT_HELIPAD );
		return landing ? &RETURN_FOR_LANDING_MACHINE : &JET_MOVE_TO_GOAL_MACHINE;
	}
	Bool landHere() const { return m_landHere; }
	/// (ours) idle while its child is parked (812990's 1011): RA3JetAIUpdate heals it at its pad and gives it its pending
	/// command then, as after Generals' RELOAD_AMMO (AI_IDLE)
	virtual Bool isIdle() const override
	{
		if ( landingIsIdle() )
			return SageState::isIdle();
		const State *now = getChild() ? getChild()->getCurrent() : nullptr;
		return now != nullptr && now->getID() == 1011;
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	/** Xfer Method
		* Version Info
		* 1: Initial version: SageState's (the child), then land here
		*/
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		SageState::xfer( xfer );
		xfer->xferBool( &m_landHere );
	}
	virtual void loadPostProcess() override { }
private:
	Bool heliMode()
	{
		const Int mode = static_cast<SageMachine *>( getMachine() )->getMode();
		return mode == 1 || mode == 2 || mode == 13;
	}
	Bool m_landHere;	///< (S7) 812610 done at the pad kept: the root's 1013 next
};
RA3ReturnForLandingState::~RA3ReturnForLandingState() { }

State *makeReturnForLanding( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3ReturnForLandingState)( machine, def ); }
Bool landsAtPad( State *state, Int arg ) { return static_cast<const RA3ReturnForLandingState *>( state )->landHere(); }

/// mode 14's 54 UnitAIReturnToSourceAndEnterState (vtable C55850, E1: enter 820BB0, update 7F49B0, exit 7F73C0): who made it (Object+228) gone: failure; else
/// the machine 804220 has it for its goal, and it is told that the drone comes (6FDB00, vt+64 with 0); a dead one too, as long as it is there.
/// CSE_RA3_SOURCE_TOLD_OLD=1: not told, and a dead one is none
class RA3ReturnToSourceState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ReturnToSourceState, "RA3ReturnToSourceState" )
public:
	RA3ReturnToSourceState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		Object *producer = TheGameLogic->findObjectByID( getMachineOwner()->getProducerID() );
		const Bool told = sourceTold();
		if ( producer == nullptr || ( !told && producer->isEffectivelyDead() ) )
			return STATE_FAILURE;
		getMachine()->setGoalObject( producer );
		getMachine()->setGoalPosition( producer->getPosition() );
		if ( told )
			if ( ContainModuleInterface *home = producer->getContainFor( getMachineOwner() ) )
				home->onObjectWantsToEnterOrExit( getMachineOwner(), WANTS_TO_ENTER );
		return enterChild();
	}
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override { releaseChild(); }
	static Bool sourceTold() { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_SOURCE_TOLD_OLD") ); }
};
RA3ReturnToSourceState::~RA3ReturnToSourceState() { }

/// 804220's 15 UnitAIEnterAndDieState (vtable C51290, E1: enter 820210, update 6018F0): who made it gone, or without a contain for it (6FDB00): failure; else handed to
/// that (vt+152), and told of no more (vt+64 with 2): done. The carrier's RA3SlaughterHordeContain is the end of it. CSE_RA3_ENTERDIE_OLD=1:
/// towards it each frame, gone within its bounding circle
class RA3EnterAndDieState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EnterAndDieState, "RA3EnterAndDieState" )
public:
	RA3EnterAndDieState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		if ( !enterDieOld() )
		{
			Object *obj = getMachineOwner();
			Object *producer = obj->getProducerID() != INVALID_ID ? TheGameLogic->findObjectByID( obj->getProducerID() ) : nullptr;
			if ( RA3JetAIUpdate::ra3Landing112( CSE_LOGIC_ENV("CSE_RA3_DRONE_HANDED_OLD") ) )
			{
				ContainModuleInterface *home = producer != nullptr ? producer->getContainFor( obj ) : nullptr;
				if ( home == nullptr )
					return STATE_FAILURE;
				home->addToContain( obj );		// (the carrier's is a SlaughterHordeContain: that is the end of it)
				if ( !obj->isDestroyed() )
					home->onObjectWantsToEnterOrExit( obj, WANTS_NEITHER );
				return STATE_SUCCESS;
			}
			// (CSE_RA3_DRONE_HANDED_OLD=1. 6FDB00's "no contain module at all": our import gives the carrier none (its SlaughterHordeContain is not
			// ours), so the producer there is enough. Round 26 D: the carrier is AlliedAntiStructureShip with a
			// SlaughterHordeContain (CanAlwaysEnter = AlliedAttackDrone, 0 % of the cost back); the original's 820210
			// succeeds on that frame; its three remaining slots: round 27)
			if ( producer == nullptr || obj->isEffectivelyDead() )
				return STATE_FAILURE;
			TheGameLogic->destroyObject( obj );
			return STATE_SUCCESS;
		}
		return step();
	}
	virtual StateReturnType update() override { return enterDieOld() ? step() : STATE_FAILURE; }
	virtual void onExit( StateExitType status ) override { }
private:
	static Bool enterDieOld()
	{
		const Bool old = CSE_LOGIC_ENV("CSE_RA3_ENTERDIE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ENTERDIE_OLD")[0] == '1';
		return old;
	}
	StateReturnType step()
	{
		Object *obj = getMachineOwner();
		const Object *producer = TheGameLogic->findObjectByID( obj->getProducerID() );
		if ( producer == nullptr || producer->isEffectivelyDead() || obj->isEffectivelyDead() )
			return STATE_FAILURE;
		const Coord3D *to = producer->getPosition();
		const Real dx = to->x - obj->getPosition()->x;
		const Real dy = to->y - obj->getPosition()->y;
		const Real radius = producer->getGeometryInfo().getBoundingCircleRadius();
		if ( dx * dx + dy * dy <= radius * radius )
		{
			TheGameLogic->destroyObject( obj );
			return STATE_SUCCESS;
		}
		if ( AIUpdateInterface *ai = obj->getAI() )
			ai->setLocomotorGoalPositionExplicit( *to );
		return STATE_CONTINUE;
	}
};
RA3EnterAndDieState::~RA3EnterAndDieState() { }

State *makeReturnToSource( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3ReturnToSourceState)( machine, def ); }
State *makeEnterAndDie( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3EnterAndDieState)( machine, def ); }

/// (F10 third, round 25 B 25.4.3, E1 + E2: C582B4) 1's conditions: 7FDEF0(50): the goal object (the producer) there, not
/// IMMOBILE, moving (its speed over 0.1: 6DDA50) and me within 50 (XY) of the machine's point -> 1010; 7FDC60(157): the
/// goal object there, not IMMOBILE, and further from the machine's point than 0.4 of its distance from me -> status 157
/// RESET_GOAL_POSITION on, -> 83 (1's cleanup takes 157 off). CSE_RA3_RETURN_ENTER_CONDS_OLD=1: no conditions, as before
Bool returnEnterCondsOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_RETURN_ENTER_CONDS_OLD") && CSE_LOGIC_ENV("CSE_RA3_RETURN_ENTER_CONDS_OLD")[0] == '1';
	return old;
}
Bool returnNearMovingSource( State *state, Int arg )
{
	if ( returnEnterCondsOld() )
		return false;
	const Object *obj = state->getMachineOwner();
	const Object *src = state->getMachineGoalObject();
	if ( src == nullptr || src->isKindOf( KINDOF_IMMOBILE ) || src->getPhysics() == nullptr
		|| !RA3PhysicsBehavior::ra3Moves( src, 0.1f ) )
		return false;
	const Coord3D *at = SageStateKernel::point( *state->getMachine() );
	const Real dx = obj->getPosition()->x - at->x, dy = obj->getPosition()->y - at->y;
	return dx * dx + dy * dy <= (Real)arg * (Real)arg;
}
Bool returnSourceMoved( State *state, Int arg )
{
	if ( returnEnterCondsOld() )
		return false;
	Object *obj = state->getMachineOwner();
	const Object *src = state->getMachineGoalObject();
	if ( src == nullptr || src->isKindOf( KINDOF_IMMOBILE ) )
		return false;
	const Coord3D *t = src->getPosition();
	const Coord3D *at = SageStateKernel::point( *state->getMachine() );
	const Coord3D *o = obj->getPosition();
	const Real mx = t->x - at->x, my = t->y - at->y, ox = t->x - o->x, oy = t->y - o->y;
	if ( mx * mx + my * my <= ( ox * ox + oy * oy ) * 0.16f )
		return false;
	RA3WeaponStatuses::set( obj, "RESET_GOAL_POSITION", TRUE );
	return true;
}
/// (C58294, E1) 1010's: 7F2430: who made it holds it (744EE0) -> 9998. A drone taken in is no more (RA3SlaughterHordeContain), so never
Bool returnHeldBySource( State *state, Int arg ) { return false; }
const SageFsm::CondDef RETURN_MOVE_CONDS[] =
{
	{ &returnNearMovingSource, 1010, 50, "the moving producer near (7FDEF0, 50)" },
	{ &returnSourceMoved, 83, 157, "the producer moved off the point (7FDC60, 157)" },
};
const SageFsm::CondDef RETURN_LAND_CONDS[] = { { &returnHeldBySource, AIR_SUCCESS, 0, "held by the producer (7F2430)" } };

/// (F10, round 24 B C2) 804220 (54's child; air24 E1 1517-1600): 1 there (812610: 1002 first) -> 1010 / 15; 1010 down
/// on its pad at the producer (+60 = 1: no parking place there -> done at once, RA3AirVerticalState) -> 15 / 15; 83
/// the point the producer's again -> 1 / 15; 15 into it. 1's and 1010's conditions: above (round 25 B)
const SageFsm::StateDef RETURN_TO_SOURCE_ROWS[] =
{
	{ 1,    "JetAIMoveToGoalState",               &makeMoveToGoal,      0, 1010, 15, RETURN_MOVE_CONDS, 2, &JET_MOVE_TO_GOAL_MACHINE, 0 },
	{ 1010, "UnitAILandState",                    &makeHostedJet,       LAND, 15, 15, RETURN_LAND_CONDS, 1, nullptr, 0 },
	{ 83,   "UnitAISetGoalPositionToTargetState", &makeSetGoalToTarget, 0, 1, 15, nullptr, 0, nullptr, 0 },
	{ 15,   "UnitAIEnterAndDieState",             &makeEnterAndDie,     0, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, nullptr, 0 },
};
const SageFsm::MachineDef RETURN_TO_SOURCE_MACHINE =
{
	"ReturnToSourceAndEnterStateMachine", 0x804220, RETURN_TO_SOURCE_ROWS,
	(UnsignedShort)( sizeof(RETURN_TO_SOURCE_ROWS) / sizeof(RETURN_TO_SOURCE_ROWS[0]) )
};

/// mode 14's 0 goes home at once (C593CC, E1: 7A8B70, always yes). In 1.12 54's failure (9999) leaves the drone without a state, idle; here it stays in 0, idle
/// too: so no while there is nothing to go to, and while the object is being made (it has no place yet)
Bool returnsToSource( State *state, Int arg )
{
	if ( RA3AIUpdateInterface::ra3MachineCreating() )
		return false;
	const Object *producer = TheGameLogic->findObjectByID( state->getMachineOwner()->getProducerID() );
	return producer != nullptr && ( RA3ReturnToSourceState::sourceTold() || !producer->isEffectivelyDead() );
}

/// (F10, round 24 B C1) CSE_RA3_STRAFE14_OLD=1: mode 14 as S8 had it (no 54 / 8, its attacks 0 / 0, the idle's stances;
/// RA3JetAIUpdate's own return to its source)
Bool strafe14Old()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_STRAFE14_OLD") && CSE_LOGIC_ENV("CSE_RA3_STRAFE14_OLD")[0] == '1';
	return old;
}

/// (F10) the aircraft roots' conditions (root_callbacks.tsv, E1): the idle's stances (7F23C0, as mode 7's) then 7F2540
/// -> 54; the attacks' 7F2540 -> 54; 54's 7F2570 -> 1 (and S7's)
const SageFsm::CondDef AIR_IDLE_CONDS[] =
{
	{ &stanceIs, RA3States::AGGRESSIVE,  RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE,    "stance AGGRESSIVE" },
	{ &stanceIs, RA3States::GUARD,       RA3AIUpdateInterface::RA3_STANCE_GUARD,         "stance GUARD" },
	{ &stanceIs, RA3States::HOLD_GROUND, RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION, "stance HOLD_POSITION" },
	{ &stanceIs, RA3States::HOLD_FIRE,   RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE,     "stance HOLD_FIRE" },
	{ &weaponNeedsReload, AIR_RETURN_FOR_LANDING, 0, "a weapon needs reloading (7F2540; S3)" },
};
const SageFsm::CondDef AIR_RELOAD_CONDS[] = { { &weaponNeedsReload, AIR_RETURN_FOR_LANDING, 0, "a weapon needs reloading (7F2540; S3)" } };
const SageFsm::CondDef HELI_RETURN_CONDS[] =
{
	{ &goalLost, 1, 0, "the goal lost (7F2570)" },
	{ &landsAtPad, 1013, 0, "at the pad kept (S7)" },
};
const SageFsm::CondDef JET_RETURN_CONDS[] = { { &goalLost, 1, 0, "the goal lost (7F2570)" } };

/// (F10) the aircraft roots' native rows over ROOT's (buildAircraftRoots): helicopters (80EE50: 1 / 2 / 13), jets (80F710:
/// 4 / 15), strafing runs (810A10: 14; round 24 B C1: 80F710's rows with 0 / 54 / 9 / 10 replaced; S8 with its _OLD)
#define AIR_COMMON_ROWS( idleConds, attackConds, attackN ) \
	{ 0, "UnitAIIdleState", &makeIdle, (Int)AI_IDLE, 0, 0, idleConds, AIR_N( idleConds ), nullptr, SageFsm::SF_IDLE }, \
	{ 1, "JetAIMoveToGoalState", &makeMoveToGoal, (Int)AI_MOVE_TO, 0, 0, nullptr, 0, &JET_MOVE_TO_GOAL_MACHINE, 0 }, \
	{ 10, "UnitAIAttackObjectState", &makeAttackObject, (Int)AI_ATTACK_OBJECT, 0, 0, attackConds, attackN, nullptr, SageFsm::SF_ATTACK }, \
	{ 11, "UnitAIForceAttackObjectState", &makeAttackObject, (Int)AI_FORCE_ATTACK_OBJECT, 0, 0, attackConds, attackN, nullptr, \
		SageFsm::SF_ATTACK }, \
	{ 9, "UnitAIAttackPositionState", &makeAttackPosition, (Int)AI_ATTACK_POSITION, 0, 0, attackConds, attackN, nullptr, \
		SageFsm::SF_ATTACK }
#define AIR_N( conds ) (UnsignedByte)( sizeof(conds) / sizeof(conds[0]) )
/// 8's frames (80EE50, 80F710, E1: 5 x CAF9D0): five seconds till 54 looks for an airfield again. CSE_RA3_AIR_WAIT5_OLD=1: a frame
const Int AIR_RETRY_FRAMES = CSE_LOGIC_ENV("CSE_RA3_AIR_WAIT5_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_WAIT5_OLD")[0] == '1' ? 1 : 5 * 15;
const SageFsm::StateDef HELI_ROOT_ROWS[] =
{
	AIR_COMMON_ROWS( AIR_IDLE_CONDS, AIR_RELOAD_CONDS, 1 ),
	{ AIR_RETURN_FOR_LANDING, "UnitAIReturnForLandingState", &makeReturnForLanding, 0, 0, 8, HELI_RETURN_CONDS, 2, nullptr, 0 },
	{ 8,    "UnitAITimedIdleState",  &makeTimedIdle, AIR_RETRY_FRAMES, AIR_RETURN_FOR_LANDING, 0, nullptr, 0, nullptr, 0 },
	{ 1013, "UnitAIParkOrientState", &makeHostedJet, PARK_ORIENT, 1010, 0, nullptr, 0, nullptr, 0 },
	{ 1010, "UnitAILandState",       &makeHostedJet, LAND, 1014, 0, nullptr, 0, nullptr, 0 },
	{ 1014, "UnitAIReloadAmmoState", &makeHostedJet, RA3JetAIUpdate::RA3_JET_RELOAD_AMMO, 1011, 1011, nullptr, 0, nullptr, 0 },
	{ 1011, "UnitAIPArkedState",     &makeParked,    0, 1011, 1011, nullptr, 0, nullptr, SageFsm::SF_IDLE },
};
const SageFsm::StateDef JET_ROOT_ROWS[] =
{
	AIR_COMMON_ROWS( AIR_IDLE_CONDS, AIR_RELOAD_CONDS, 1 ),
	{ AIR_RETURN_FOR_LANDING, "UnitAIReturnForLandingState", &makeReturnForLanding, 0, 0, 8, JET_RETURN_CONDS, 1, nullptr, 0 },
	{ 8,    "UnitAITimedIdleState",  &makeTimedIdle, AIR_RETRY_FRAMES, AIR_RETURN_FOR_LANDING, 0, nullptr, 0, nullptr, 0 },
};
const SageFsm::CondDef STRAFE_OLD_IDLE_CONDS[] =
{
	{ &stanceIs, RA3States::AGGRESSIVE,  RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE,    "stance AGGRESSIVE" },
	{ &stanceIs, RA3States::GUARD,       RA3AIUpdateInterface::RA3_STANCE_GUARD,         "stance GUARD" },
	{ &stanceIs, RA3States::HOLD_GROUND, RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION, "stance HOLD_POSITION" },
	{ &stanceIs, RA3States::HOLD_FIRE,   RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE,     "stance HOLD_FIRE" },
};
const SageFsm::StateDef STRAFE_OLD_ROWS[] =
{
	AIR_COMMON_ROWS( STRAFE_OLD_IDLE_CONDS, nullptr, 0 ),
};
/// (round 24 B C1, 810A10 E1 + E2) 0: idle, 7A8B70 -> 54; 54 ReturnToSourceAndEnter (the root's 9998 / 9999: our default
/// 0); 9 / 10: 54 / 54, 7F2540 -> 54; 11 and 8 as the jets' (80F710)
const SageFsm::CondDef STRAFE_IDLE_CONDS[] = { { &returnsToSource, AIR_RETURN_FOR_LANDING, 0, "always (7A8B70), while there is where to go" } };
const SageFsm::StateDef STRAFE_ROOT_ROWS[] =
{
	{ 0, "UnitAIIdleState", &makeIdle, (Int)AI_IDLE, 0, 0, STRAFE_IDLE_CONDS, 1, nullptr, SageFsm::SF_IDLE },
	{ 1, "JetAIMoveToGoalState", &makeMoveToGoal, (Int)AI_MOVE_TO, 0, 0, nullptr, 0, &JET_MOVE_TO_GOAL_MACHINE, 0 },
	{ 10, "UnitAIAttackObjectState", &makeAttackObject, (Int)AI_ATTACK_OBJECT, AIR_RETURN_FOR_LANDING, AIR_RETURN_FOR_LANDING,
		AIR_RELOAD_CONDS, 1, nullptr, SageFsm::SF_ATTACK },
	{ 11, "UnitAIForceAttackObjectState", &makeAttackObject, (Int)AI_FORCE_ATTACK_OBJECT, 0, 0, AIR_RELOAD_CONDS, 1, nullptr,
		SageFsm::SF_ATTACK },
	{ 9, "UnitAIAttackPositionState", &makeAttackPosition, (Int)AI_ATTACK_POSITION, AIR_RETURN_FOR_LANDING, AIR_RETURN_FOR_LANDING,
		AIR_RELOAD_CONDS, 1, nullptr, SageFsm::SF_ATTACK },
	{ AIR_RETURN_FOR_LANDING, "UnitAIReturnToSourceAndEnterState", &makeReturnToSource, 0, 0, 0, nullptr, 0, &RETURN_TO_SOURCE_MACHINE, 0 },
	{ 8, "UnitAITimedIdleState", &makeTimedIdle, AIR_RETRY_FRAMES, AIR_RETURN_FOR_LANDING, 0, nullptr, 0, nullptr, 0 },
};
#undef AIR_COMMON_ROWS
#undef AIR_N

/// (F10) RA3JetAIUpdate's own states, neutral (HeliAIStateMachine's rows: Red Alert 3's aircraft have no runway, NeedsRunway
/// No), under 3000 + n; their success and failure as there
#define JET_ID( s ) ( JET_ONLY_BASE + (StateID)RA3JetAIUpdate::s - 1000 )
#define JET_ROW( s, cls, success, failure ) { JET_ID( s ), cls, &makeJetNeutral, (Int)RA3JetAIUpdate::s, success, failure, nullptr, 0, nullptr, 0 }
#if RETAIL_COMPATIBLE_CRC
#define JET_DOWN_FAILURE 0
#else
#define JET_DOWN_FAILURE JET_ID( RA3_JET_TAKING_OFF )
#endif
const SageFsm::StateDef JET_ROWS[] =
{
	JET_ROW( RA3_JET_RETURNING_FOR_LANDING, "JetOrHeliReturnForLandingState", JET_ID( RA3_JET_LANDING_AWAIT_CLEARANCE ),
		JET_ID( RA3_JET_RETURN_TO_DEAD_AIRFIELD ) ),
	JET_ROW( RA3_JET_TAKING_OFF_AWAIT_CLEARANCE, "SuccessState", JET_ID( RA3_JET_TAKING_OFF ), 0 ),
	JET_ROW( RA3_JET_TAKING_OFF, "HeliTakeoffOrLandingState", 0, 0 ),
	JET_ROW( RA3_JET_LANDING_AWAIT_CLEARANCE, "SuccessState", JET_ID( RA3_JET_ORIENT_FOR_PARKING_PLACE ), 0 ),
	JET_ROW( RA3_JET_ORIENT_FOR_PARKING_PLACE, "UnitAIParkOrientState", JET_ID( RA3_JET_LANDING ), 0 ),
	JET_ROW( RA3_JET_LANDING, "HeliTakeoffOrLandingState", JET_ID( RA3_JET_RELOAD_AMMO ), JET_DOWN_FAILURE ),
	JET_ROW( RA3_JET_RELOAD_AMMO, "JetOrHeliReloadAmmoState", 0, JET_DOWN_FAILURE ),
	JET_ROW( RA3_JET_RETURN_TO_DEAD_AIRFIELD, "JetOrHeliReturningToDeadAirfieldState", JET_ID( RA3_JET_CIRCLING_DEAD_AIRFIELD ),
		JET_ID( RA3_JET_RETURN_TO_DEAD_AIRFIELD ) ),
	JET_ROW( RA3_JET_CIRCLING_DEAD_AIRFIELD, "JetOrHeliCirclingDeadAirfieldState", 0, 0 ),
	JET_ROW( RA3_JET_TAXI_FROM_HANGAR, "JetOrHeliTaxiState", 0, 0 ),
	JET_ROW( RA3_JET_LAND_HERE, "RA3LandHereState", 0, 0 ),
};
#undef JET_DOWN_FAILURE
#undef JET_ROW
#undef JET_ID

/// (F10) the aircraft roots: ROOT's rows (the first, 0, the default; the helicopters' 1011, buildAircraftRoots), the native ones over them by number (appended when ROOT has none: 54, 1013 ...; not the attacks
/// with CSE_RA3_ATTACK_OLD=1), then JET_ROWS. Filled when the table is registered
enum { AIR_HELI = 0, AIR_JET, AIR_STRAFE, AIR_GUNSHIP, AIR_VARIANTS };
const UnsignedShort AIR_ROWS_MAX = (UnsignedShort)( sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) + 32 );
SageFsm::StateDef s_airRows[AIR_VARIANTS][ sizeof(ROOT_ROWS) / sizeof(ROOT_ROWS[0]) + 32 ];
SageFsm::MachineDef s_airRoot[AIR_VARIANTS] =
{
	{ "RA3HeliRoot", 0, s_airRows[AIR_HELI], 0 },
	{ "RA3JetRoot", 0, s_airRows[AIR_JET], 0 },
	{ "RA3StrafeRoot", 0, s_airRows[AIR_STRAFE], 0 },
	{ "RA3GunshipRoot", 0x81CF70, s_airRows[AIR_GUNSHIP], 0 },
};

/// (F10) a row over the one of its number in rows[0..n), or appended
/// (rules 4, S-E2a = SM-13 S-1 (b); r28 C 28.3.4, E1: C540E8's vt+80 811F90 -> 811E40) the jets' 33 (80F710's
/// UnitAIAttackMoveToGoalState, C540E8) and its child: 1002 take off (-> 1 / 9999), 1 JetAIMoveToGoal (812610; -> 9998 /
/// 9999; C597B8 = 80DCB0 -> 10, r34 E R34-46 (8), E1: our attackMoveVictim, F4's), 10 the attack (C548C0; -> 1 / 1, no
/// condition) on the owner's victim (goal type 0, as F4's nested 10). 33's own enter and cleanup (C540E8's 8000E0 and
/// 801A40, E1) are as mode 7's (RA3UnitAttackMoveToGoalState: 153); the 10's child is picked by the victim (7EE700, E1:
/// airAttackChildOld); 33's success / failure 0 / 0 (80F710, E1). CSE_RA3_JET33_OLD=1: 33 neutral (Generals' AIAttackMoveToState), as before; CSE_RA3_JET33_COND_OLD=1: its
/// 1 without the condition (r28 C: never to 10)
Bool jet33Old()
{
	return CSE_LOGIC_ENV("CSE_RA3_JET33_OLD") && CSE_LOGIC_ENV("CSE_RA3_JET33_OLD")[0] == '1';
}
Bool jet33CondOld()
{
	return CSE_LOGIC_ENV("CSE_RA3_JET33_COND_OLD") && CSE_LOGIC_ENV("CSE_RA3_JET33_COND_OLD")[0] == '1';
}
/// CustomSageEngine (rules 4, C37-3; IDA round 37 C R37-42 #49, E1 + E2: r27 state_defs_r27.tsv, 80F710's and 80EE50's 33
/// JetAIAttackMoveToGoalState with success / failure 0 / 0 and the condition tables C591FC / C590BC, both
/// { 7F2540 -> 54 UnitAIReturnForLandingState }): a jet attack-moving whose weapons need reloading (7F2540,
/// weaponNeedsReload) goes back to land and reload at once, as on the other attack roots (AIR_RELOAD_CONDS); S-E2a's
/// native 33 had no condition, so it went on to its point first (its idle's 7F2540 then). Only in a rules-4 game
/// (RA3Pathfinder::ra3Rules4Game): else, and with CSE_RA3_JET33_RELOAD_OLD=1, the condition is never true (as before)
Bool jet33ReloadOld()
{
	return CSE_LOGIC_ENV("CSE_RA3_JET33_RELOAD_OLD") && CSE_LOGIC_ENV("CSE_RA3_JET33_RELOAD_OLD")[0] == '1';
}
Bool jet33NeedsReload( State *state, Int arg )
{
	return RA3Pathfinder::ra3Rules4Game() && !jet33ReloadOld() && weaponNeedsReload( state, arg );
}
const SageFsm::CondDef JET33_RELOAD_CONDS[] = { { &jet33NeedsReload, AIR_RETURN_FOR_LANDING, 0, "a weapon needs reloading (7F2540; C37-3)" } };
const SageFsm::CondDef JET_ATTACK_MOVE_GOAL_CONDS[] = { { &attackMoveVictim, 10, 0, "victim to attack (C597B8 = 80DCB0)" } };
#define JET33_ROWS( conds, n ) \
	{ 1002, "UnitAITakeOffState",      &makeHostedJet,    TAKE_OFF, 1, AIR_FAILURE, nullptr, 0, nullptr, 0 }, \
	{ 1,    "JetAIMoveToGoalState",    &makeMoveToGoal,   0, AIR_SUCCESS, AIR_FAILURE, conds, n, &JET_MOVE_TO_GOAL_MACHINE, 0 }, \
	{ 10,   "UnitAIAttackObjectState", &makeAttackVictim, (Int)AI_ATTACK_OBJECT, 1, 1, nullptr, 0, &JET_ATTACK_STATIC_MACHINE, \
		SageFsm::SF_ATTACK }
const SageFsm::StateDef JET_ATTACK_MOVE_TO_GOAL_ROWS[] = { JET33_ROWS( JET_ATTACK_MOVE_GOAL_CONDS, 1 ) };
const SageFsm::StateDef JET_ATTACK_MOVE_TO_GOAL_NOCOND_ROWS[] = { JET33_ROWS( nullptr, 0 ) };
#undef JET33_ROWS
const SageFsm::MachineDef JET_ATTACK_MOVE_TO_GOAL_MACHINE =
{
	"JetAttackMoveToGoalStateMachine", 0x811E40, JET_ATTACK_MOVE_TO_GOAL_ROWS,
	(UnsignedShort)( sizeof(JET_ATTACK_MOVE_TO_GOAL_ROWS) / sizeof(JET_ATTACK_MOVE_TO_GOAL_ROWS[0]) )
};
const SageFsm::MachineDef JET_ATTACK_MOVE_TO_GOAL_NOCOND_MACHINE =
{
	"JetAttackMoveToGoalStateMachine", 0x811E40, JET_ATTACK_MOVE_TO_GOAL_NOCOND_ROWS,
	(UnsignedShort)( sizeof(JET_ATTACK_MOVE_TO_GOAL_NOCOND_ROWS) / sizeof(JET_ATTACK_MOVE_TO_GOAL_NOCOND_ROWS[0]) )
};
const SageFsm::StateDef JET_ATTACK_MOVE_ROW =
	{ ra3Of( AI_ATTACK_MOVE_TO ), "UnitAIAttackMoveToGoalState", &makeAttackMoveToGoal, (Int)AI_ATTACK_MOVE_TO,
		ra3Of( AI_IDLE ), ra3Of( AI_IDLE ), nullptr, 0, &JET_ATTACK_MOVE_TO_GOAL_MACHINE, 0 };

/// 1007 UnitAIMoveToRallyPointState (vtable C54238, E1: enter 81EC90, update 7F49B0, exit 7F73C0; 0 / 0) and its machine 812850: 1002, then 1 to the rally point
/// of who made it. No code of 1.12 has its number (E2: no such constant but in the builders 80EE50 and 80F710), so nobody is ever in it; here
/// only RA3ParkingPlaceBehaviorOld's way out goes to it, with the point already set. CSE_RA3_RALLY1007_OLD=1: no 1007 row
Bool rally1007Old()
{
	return CSE_LOGIC_ENV("CSE_RA3_RALLY1007_OLD") && CSE_LOGIC_ENV("CSE_RA3_RALLY1007_OLD")[0] == '1';
}
class RA3MoveToRallyPointState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoveToRallyPointState, "RA3MoveToRallyPointState" )
public:
	RA3MoveToRallyPointState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }
	/// (C54238's +36: 7A8B70, E2) idle all its way there. CSE_RA3_WAIT_IDLE_OLD=1: as its child machine
	virtual Bool isIdle() const override { return stateOf112( CSE_LOGIC_ENV("CSE_RA3_WAIT_IDLE_OLD") ) || SageState::isIdle(); }
	virtual StateReturnType onEnter() override { return enterChild(); }
	virtual StateReturnType update() override { return updateChild(); }
	virtual void onExit( StateExitType status ) override { releaseChild(); }
};
RA3MoveToRallyPointState::~RA3MoveToRallyPointState() { }

State *makeMoveToRallyPoint( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3MoveToRallyPointState)( machine, def ); }
const SageFsm::StateDef MOVE_TO_RALLY_POINT_ROWS[] =
{
	{ 1002, "UnitAITakeOffState",    &makeHostedJet,  TAKE_OFF, 1, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 1,    "UnitAIMoveToGoalState", &makeMoveToGoal, 0, AIR_SUCCESS, AIR_FAILURE, nullptr, 0, &MOVE_TO_GOAL_MACHINE, 0 },
};
const SageFsm::MachineDef MOVE_TO_RALLY_POINT_MACHINE =
{
	"MoveToRallyPointStateMachine", 0x812850, MOVE_TO_RALLY_POINT_ROWS,
	(UnsignedShort)( sizeof(MOVE_TO_RALLY_POINT_ROWS) / sizeof(MOVE_TO_RALLY_POINT_ROWS[0]) )
};
const SageFsm::StateDef RALLY_POINT_ROW =
	{ 1007, "UnitAIMoveToRallyPointState", &makeMoveToRallyPoint, -1, 0, 0, nullptr, 0, &MOVE_TO_RALLY_POINT_MACHINE, 0 };

/// the aircraft's 2, 3, 4 and 5 (80EE50, 80F710, 810A10, E1): all four UnitAIFollowWaypointPathState (vtable C54E60, enter
/// 7F5E30: neither as a team nor exact), its child 802830. param: what the state goes by (RA3UnitFollowWaypointPathState)
#define AIR_WAYPOINT_ROW( state ) \
	{ ra3Of( state ), "UnitAIFollowWaypointPathState", &makeFollowWaypointPath, (Int)AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, 0, 0, nullptr, 0, \
		&FOLLOW_WAYPOINT_PATH_MACHINE, 0 }
const SageFsm::StateDef AIR_WAYPOINT_ROWS[] =
{
	AIR_WAYPOINT_ROW( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM ),
	AIR_WAYPOINT_ROW( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS ),
	AIR_WAYPOINT_ROW( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT ),
	AIR_WAYPOINT_ROW( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT ),
};
#undef AIR_WAYPOINT_ROW

/// (06b) the aircraft's stances: 16, 93, 94 (each 7F2540 -> 54) and 95, success and failure 0 (E1, the tables: 80EE50, 810B20 and 81DE50
/// the helicopters', 80F710 the jets', 810A10 the strafing runs'; the classes are mode 7's: C55130 / C572A0 enter 7F62C0, C546F0
/// 7F4540, C551A0 7F6380, C51658 7EED50). Their children are mode 7's too (8370C0, 8016A0, 820760), but for the jets' 16
/// JetAIGuardPositionState: 8377B0 is 8370C0 with its 1 replaced by JetAIMoveToGoalState (C541C8, child 812610: it takes off first).
/// The attack in them is the aircraft's own machine, by the victim (JET_ATTACK_STATIC_MACHINE here: RA3UnitAttackObjectState::childDef).
/// The gunships' (mode 16: ra3ep1_1.0 81CF70, E2, its rows read from the code) are the jets' too: 0 with the four stance conditions, 93 and 16
/// (JetAIGuardPositionState) and 94 with one to 54, 95 with none. CSE_RAU_GUNSHIP_STANCE_OLD=1: none of them, 0 looks for targets, as before
#define AIR_GUARD_ROWS( class1, child1 ) \
	{ 1,  class1, &makeMoveToGoal, 0, 0, 0, GUARD_WAIT_CONDS, 1, child1, 0 }, \
	{ 0,  "UnitAIGuardIdleState", &makeBusy, 0, 0, 0, GUARD_WAIT_CONDS, 1, nullptr, SageFsm::SF_IDLE | SageFsm::SF_GUARD_IDLE }, \
	{ 10, "UnitAIAttackObjectState", &makeAttackVictim, (Int)AI_ATTACK_OBJECT, 1, 1, GUARD_ATTACK_CONDS, 2, &JET_ATTACK_STATIC_MACHINE, \
		SageFsm::SF_ATTACK }, \
	{ 8,  "UnitAITimedIdleState", &makeTimedIdle, GUARD_WAIT_FRAMES, 1, 0, nullptr, 0, nullptr, SageFsm::SF_IDLE }
const SageFsm::StateDef HELI_GUARD_POSITION_ROWS[] = { AIR_GUARD_ROWS( "UnitAIMoveToGuardGoalState", &MOVE_TO_GOAL_MACHINE ) };
const SageFsm::StateDef JET_GUARD_POSITION_ROWS[] = { AIR_GUARD_ROWS( "JetAIMoveToGoalState", &JET_MOVE_TO_GOAL_MACHINE ) };
#undef AIR_GUARD_ROWS
const SageFsm::MachineDef HELI_GUARD_POSITION_MACHINE =
{
	"GuardPositionStateMachine", 0x8370C0, HELI_GUARD_POSITION_ROWS,
	(UnsignedShort)( sizeof(HELI_GUARD_POSITION_ROWS) / sizeof(HELI_GUARD_POSITION_ROWS[0]) )
};
const SageFsm::MachineDef JET_GUARD_POSITION_MACHINE =
{
	"JetGuardPositionStateMachine", 0x8377B0, JET_GUARD_POSITION_ROWS,
	(UnsignedShort)( sizeof(JET_GUARD_POSITION_ROWS) / sizeof(JET_GUARD_POSITION_ROWS[0]) )
};
const SageFsm::StateDef AIR_AGGRESSIVE_ROWS[] =
{
	{ 0,  "UnitAIGuardIdleState",    &makeStanceIdle,   0, 0, 0, GUARD_WAIT_CONDS, 1, nullptr, SageFsm::SF_IDLE | SageFsm::SF_GUARD_IDLE },
	{ 10, "UnitAIAttackObjectState", &makeAttackVictim, (Int)AI_ATTACK_OBJECT, 0, 0, nullptr, 0, &JET_ATTACK_STATIC_MACHINE, SageFsm::SF_ATTACK },
};
const SageFsm::MachineDef AIR_AGGRESSIVE_MACHINE =
{
	"AggressiveStateMachine", 0x8016A0, AIR_AGGRESSIVE_ROWS, (UnsignedShort)( sizeof(AIR_AGGRESSIVE_ROWS) / sizeof(AIR_AGGRESSIVE_ROWS[0]) )
};
const SageFsm::StateDef HELI_GUARD_ROW =
	{ ra3Of( AI_GUARD ), "UnitAIGuardPositionState", &makeGuard, (Int)AI_GUARD, 0, 0, AIR_RELOAD_CONDS, 1, &HELI_GUARD_POSITION_MACHINE, 0 };
const SageFsm::StateDef JET_GUARD_ROW =
	{ ra3Of( AI_GUARD ), "JetAIGuardPositionState", &makeGuard, (Int)AI_GUARD, 0, 0, AIR_RELOAD_CONDS, 1, &JET_GUARD_POSITION_MACHINE, 0 };
const SageFsm::StateDef AIR_STANCE_ROWS[] =
{
	{ RA3States::AGGRESSIVE,  "AIAggressiveState",     &makeGuard,      -1, 0, 0, AIR_RELOAD_CONDS, 1, &AIR_AGGRESSIVE_MACHINE, 0 },
	{ RA3States::HOLD_GROUND, "UnitAIHoldGroundState", &makeHoldGround, -1, 0, 0, AIR_RELOAD_CONDS, 1, &HOLD_GROUND_MACHINE, 0 },
	{ RA3States::HOLD_FIRE,   "UnitAIHoldFireState",   &makeStanceIdle, -1, 0, 0, nullptr, 0, nullptr, SageFsm::SF_IDLE },
};

void airRow( SageFsm::StateDef *rows, UnsignedShort &n, const SageFsm::StateDef &row )
{
	for ( UnsignedShort i = 0; i < n; ++i )
		if ( rows[i].id == row.id )
		{
			rows[i] = row;
			return;
		}
	if ( n < AIR_ROWS_MAX )
		rows[n++] = row;
	else
		DEBUG_CRASH( ( "RA3FsmTable: the aircraft roots' rows are full" ) );
}

/// 811CC0 JetAttackMoveFollowWaypointPathStateMachine and 811B40 JetAttackMoveFollowPathAsTeamStateMachine (E1): 813190's and 813070's rows, with 1002
/// UnitAITakeOffState (-> 104) and 104 UnitAIAttemptSkipMoveState (-> success, 86) put in after 84. 83 is the first of both, so nothing goes to 1002
#define JET_FOLLOW_TAIL \
	{ 1002, "UnitAITakeOffState",         &makeHostedJet,       TAKE_OFF, 104, AIR_FAILURE, nullptr, 0, nullptr, 0 }, \
	{ 104,  "UnitAIAttemptSkipMoveState", &makeAttemptSkipMove, 0, AIR_SUCCESS, 86, nullptr, 0, nullptr, 0 }, \
	{ 10,   "UnitAIAttackObjectState",    &makeAttackVictim,    (Int)AI_ATTACK_OBJECT, 83, 83, nullptr, 0, &JET_ATTACK_STATIC_MACHINE, SageFsm::SF_ATTACK }
const SageFsm::StateDef JET_ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_ROWS[] =
{
	{ 83, "UnitAIStartWaypointPathMoveState", &makeStartWaypointPathMove, 0, 85, AIR_SUCCESS, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAICreatePathState",            &makeCreatePath,            1, 86, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",            &makeMoveToGoalOnPath,      0, 84, AIR_FAILURE, ATTACK_MOVE_WAYPOINT_CONDS, 2, nullptr, 0 },
	{ 84, "UnitAIEndWaypointPathMoveState",   &makeEndWaypointPathMove,   0, AIR_SUCCESS, 83, nullptr, 0, nullptr, 0 },
	JET_FOLLOW_TAIL,
};
const SageFsm::StateDef JET_ATTACK_MOVE_FOLLOW_PATH_ROWS[] =
{
	{ 83, "UnitAIStartPathMoveState", &makeStartPathMove,    0, 85, AIR_SUCCESS, nullptr, 0, nullptr, 0 },
	{ 85, "UnitAICreatePathState",    &makeCreatePath,       1, 86, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	{ 86, "UnitAIMoveOnPathState",    &makeMoveToGoalOnPath, 0, 84, AIR_FAILURE, ATTACK_MOVE_PATH_CONDS, 2, nullptr, 0 },
	{ 84, "UnitAIEndPathMoveState",   &makeEndPathMove,      0, 83, AIR_FAILURE, nullptr, 0, nullptr, 0 },
	JET_FOLLOW_TAIL,
};
#undef JET_FOLLOW_TAIL
const SageFsm::MachineDef JET_ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_MACHINE =
{
	"JetAttackMoveFollowWaypointPathStateMachine", 0x811CC0, JET_ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_ROWS,
	(UnsignedShort)( sizeof(JET_ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_ROWS) / sizeof(JET_ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_ROWS[0]) )
};
const SageFsm::MachineDef JET_ATTACK_MOVE_FOLLOW_PATH_MACHINE =
{
	"JetAttackMoveFollowPathAsTeamStateMachine", 0x811B40, JET_ATTACK_MOVE_FOLLOW_PATH_ROWS,
	(UnsignedShort)( sizeof(JET_ATTACK_MOVE_FOLLOW_PATH_ROWS) / sizeof(JET_ATTACK_MOVE_FOLLOW_PATH_ROWS[0]) )
};
/// 80F710, 80EE50, 810A10 (E1): 34 and 35 JetAIAttackMoveFollowWaypointPathState (C57220: 7F5E30, 7F49B0, 7F5EC0, as 3's), 59
/// JetAIAttackMoveFollowPathAsTeamState (C571A0) and 52 UnitAIFollowPathState, both 7F5BF0, 7F49B0, 7F5C30. Our orders give a path as 6 (and 7): 52's class too
const SageFsm::StateDef AIR_PATH_ROWS[] =
{
	{ ra3Of( AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS ), "JetAIAttackMoveFollowWaypointPathState", &makeFollowWaypointPath,
		(Int)AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, 0, 0, nullptr, 0, &JET_ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_MACHINE, SageFsm::SF_WAS_GENERALS },
	{ ra3Of( AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM ), "JetAIAttackMoveFollowWaypointPathState", &makeFollowWaypointPath,
		(Int)AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM, 0, 0, nullptr, 0, &JET_ATTACK_MOVE_FOLLOW_WAYPOINT_PATH_MACHINE, SageFsm::SF_WAS_GENERALS },
	{ RA3States::ATTACKMOVE_FOLLOW_PATH_AS_TEAM, "JetAIAttackMoveFollowPathAsTeamState", &makeFollowPath, -1, 0, 0, nullptr, 0,
		&JET_ATTACK_MOVE_FOLLOW_PATH_MACHINE, 0 },
	{ ra3Of( AI_FOLLOW_PATH ), "UnitAIFollowPathState", &makeFollowPath, (Int)AI_FOLLOW_PATH, 0, 0, nullptr, 0, &FOLLOW_PATH_MACHINE,
		SageFsm::SF_WAS_GENERALS },
	{ ra3Of( AI_FOLLOW_EXITPRODUCTION_PATH ), "UnitAIFollowPathState", &makeFollowPath, (Int)AI_FOLLOW_EXITPRODUCTION_PATH, 0, 0, nullptr, 0,
		&FOLLOW_PATH_MACHINE, SageFsm::SF_WAS_GENERALS },
};

static Bool gunshipStancesOn() { return stateOf112( CSE_LOGIC_ENV("CSE_RAU_GUNSHIP_STANCE_OLD") ); }

/// (80EE50, 80F710, 810A10, 810B20, 81DE50, 81CF70, E1) no aircraft enters (15: 796E70 is 54), gives way (26), leaves (38), turns to face something (36, 37) or is
/// busy (42) by a state of its root's, and only a helicopter evacuates (28): the order leaves it without one. CSE_RA3_AIR_ROOT_OLD=1: they do, as before
static void dropGroundRows( const SageFsm::MachineDef *root, SageFsm::StateDef *rows, UnsignedShort &count, Bool heli )
{
	if ( !rootRowsOf112() || !stateOf112( CSE_LOGIC_ENV("CSE_RA3_AIR_ROOT_OLD") ) )
		return;
	static const Int GROUND[] = { AI_ENTER, AI_MOVE_OUT_OF_THE_WAY, AI_EXIT, AI_FACE_OBJECT, AI_FACE_POSITION, AI_BUSY };
	UnsignedShort kept = 0;
	for ( UnsignedShort i = 0; i < count; ++i )
	{
		const StateID id = rows[i].id;
		Bool ground = !heli && id == ra3Of( AI_MOVE_AND_EVACUATE );
		for ( const Int state : GROUND )
			ground = ground || id == ra3Of( state );
		if ( ground )
			s_droppedRows.push_back( { root, rows[i] } );
		else
			rows[kept++] = rows[i];
	}
	count = kept;
}
void buildAircraftRoots()
{
	const Bool s8 = strafe14Old();
	const SageFsm::StateDef *native[AIR_VARIANTS] = { HELI_ROOT_ROWS, JET_ROOT_ROWS, s8 ? STRAFE_OLD_ROWS : STRAFE_ROOT_ROWS, JET_ROOT_ROWS };
	const UnsignedShort count[AIR_VARIANTS] =
	{
		(UnsignedShort)( sizeof(HELI_ROOT_ROWS) / sizeof(HELI_ROOT_ROWS[0]) ),
		(UnsignedShort)( sizeof(JET_ROOT_ROWS) / sizeof(JET_ROOT_ROWS[0]) ),
		s8 ? (UnsignedShort)( sizeof(STRAFE_OLD_ROWS) / sizeof(STRAFE_OLD_ROWS[0]) )
			: (UnsignedShort)( sizeof(STRAFE_ROOT_ROWS) / sizeof(STRAFE_ROOT_ROWS[0]) ),
		(UnsignedShort)( sizeof(JET_ROOT_ROWS) / sizeof(JET_ROOT_ROWS[0]) ),
	};
	for ( Int v = 0; v < AIR_VARIANTS; ++v )
	{
		UnsignedShort n = 0;
		for ( UnsignedShort i = 0; i < ROOT_COUNT; ++i )
			s_airRows[v][n++] = ROOT_ROWS[i];
		for ( UnsignedShort i = 0; i < count[v]; ++i )
		{
			SageFsm::StateDef row = native[v][i];
			if ( attackOld() && ( row.make == &makeAttackObject || row.make == &makeAttackPosition ) )
				continue;	// (F3: CSE_RA3_ATTACK_OLD=1, the attacks neutral)
			if ( v == AIR_GUNSHIP )
			{
				if ( row.id == ra3Of( AI_ATTACK_OBJECT ) || row.id == ra3Of( AI_FORCE_ATTACK_OBJECT ) )
					row.child = &GUNSHIP_ATTACK_OBJECT_MACHINE;
				else if ( row.id == ra3Of( AI_ATTACK_POSITION ) )
					row.child = &GUNSHIP_ATTACK_POSITION_MACHINE;
			}
			airRow( s_airRows[v], n, row );
		}
		if ( sageAIStates112() )
			for ( const SageFsm::StateDef &row : AIR_WAYPOINT_ROWS )
				airRow( s_airRows[v], n, row );
		if ( airStanceRootsOn() && !guardOld() && !stanceRootsOld() && ( v != AIR_GUNSHIP || gunshipStancesOn() ) )
		{
			airRow( s_airRows[v], n, v == AIR_HELI ? HELI_GUARD_ROW : JET_GUARD_ROW );
			for ( const SageFsm::StateDef &row : AIR_STANCE_ROWS )
				airRow( s_airRows[v], n, row );
		}
		// (S-E2a S-1 (b)) the jets' and helicopters' 33 (80F710: modes 4 / 15 / 16; 80EE50: modes 1 / 2 / 13), unless CSE_RA3_JET33_OLD=1
		// (810A10, E1: the strafing runs' too)
		if ( ( v == AIR_JET || v == AIR_GUNSHIP || ( v == AIR_HELI && !rauAiFsmOld() ) || ( v == AIR_STRAFE && !s8 && rootRowsOf112() ) ) && !jet33Old() )
		{
			SageFsm::StateDef row = JET_ATTACK_MOVE_ROW;
			row.child = jet33CondOld() ? &JET_ATTACK_MOVE_TO_GOAL_NOCOND_MACHINE : &JET_ATTACK_MOVE_TO_GOAL_MACHINE;
			// (rules 4, C37-3) 80F710's 33: { 7F2540 -> 54 } (never true outside rules 4 or with CSE_RA3_JET33_RELOAD_OLD=1)
			row.conds = JET33_RELOAD_CONDS;
			row.numConds = 1;
			airRow( s_airRows[v], n, row );
		}
		if ( !specialPower96Old() )
			airRow( s_airRows[v], n, DO_SPECIAL_POWER_AIR_ROW );	// (F7)
		// (rules 4, SM-14 1007) 1007 (80EE50 / 80F710 / 810A10), unless CSE_RA3_RALLY1007_OLD=1
		if ( !rally1007Old() )
			airRow( s_airRows[v], n, RALLY_POINT_ROW );
		if ( v == AIR_HELI )
		{
			if ( !( CSE_LOGIC_ENV("CSE_RA3_HELI_EVACUATE28_OLD") && CSE_LOGIC_ENV("CSE_RA3_HELI_EVACUATE28_OLD")[0] == '1' ) )
				airRow( s_airRows[v], n, HELI_EVACUATE_ROW );
			if ( !( CSE_LOGIC_ENV("CSE_RA3_HELI_BOARD68_OLD") && CSE_LOGIC_ENV("CSE_RA3_HELI_BOARD68_OLD")[0] == '1' ) )
				for ( const SageFsm::StateDef &row : HELI_TRANSPORT_ROWS )
					airRow( s_airRows[v], n, row );
		}
		// (8006A0 / 81EB30, E1: 1.12 has one take-off and one landing) our own rows up and down are they too.
		// CSE_RA3_AIR_ROWS1002_OLD=1: Zero Hour's HeliTakeoffOrLandingState, as before
		const Bool rows1002 = !( CSE_LOGIC_ENV("CSE_RA3_AIR_ROWS1002_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_ROWS1002_OLD")[0] == '1' );
		for ( SageFsm::StateDef row : JET_ROWS )
		{
			if ( rows1002 && ( row.param == RA3JetAIUpdate::RA3_JET_TAKING_OFF || row.param == RA3JetAIUpdate::RA3_JET_LANDING ) )
			{
				row.make = &makeHostedJet;
				row.param = row.param == RA3JetAIUpdate::RA3_JET_LANDING ? LAND : TAKE_OFF;
			}
			airRow( s_airRows[v], n, row );
		}
		// (80EE50 adds 1011 UnitAIPArkedState first, E1: a helicopter is in it from its making till its first order, no look for targets, no
		// stance). CSE_RA3_AIR_BORN_STATE_OLD=1: in 0, as before
		if ( v == AIR_HELI && !( CSE_LOGIC_ENV("CSE_RA3_AIR_BORN_STATE_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_BORN_STATE_OLD")[0] == '1' ) )
			for ( UnsignedShort i = 1; i < n; ++i )
				if ( s_airRows[v][i].id == 1011 )
				{
					const SageFsm::StateDef first = s_airRows[v][i];
					for ( UnsignedShort k = i; k > 0; --k )
						s_airRows[v][k] = s_airRows[v][k - 1];
					s_airRows[v][0] = first;
					break;
				}
		if ( rootRowsOf112() && !attackMoveOld() )
			for ( const SageFsm::StateDef &row : AIR_PATH_ROWS )
				airRow( s_airRows[v], n, row );
		if ( moveDelete30On() )
			airRow( s_airRows[v], n, MOVE_TO_AND_DELETE_ROW );
		if ( attackSquadOn() )
		{
			// (80EE50, 80F710, 810A10: with the attacks' condition, 7F2540 -> 54)
			SageFsm::StateDef row = ATTACK_SQUAD_ROW;
			row.conds = AIR_RELOAD_CONDS;
			row.numConds = 1;
			airRow( s_airRows[v], n, row );
		}
		dropForeignRows( s_airRows[v], n );
		dropGroundRows( &s_airRoot[v], s_airRows[v], n, v == AIR_HELI );
		s_airRoot[v].count = n;
	}
}

/// (F10) a mode's root: the aircraft's when native; an aircraft mode not native: nullptr (RA3JetAIUpdate's own machine, as
/// before; no plain AI module has an aircraft mode in the data), CSE_RA3_AIRCRAFT_OLD=1: ROOT, exactly as before
const SageFsm::MachineDef *aircraftRoot( Int mode )
{
	if ( aircraftOld() )
		return &ROOT;
	if ( !aircraftNative( mode ) )
		return nullptr;
	if ( mode == 16 && !rauAiFsmOld() && rauGunshipFsmOn() )
		return &s_airRoot[AIR_GUNSHIP];
	return mode == 14 ? &s_airRoot[AIR_STRAFE] : ( mode == 4 || mode == 15 || mode == 16 ) ? &s_airRoot[AIR_JET] : &s_airRoot[AIR_HELI];
}

const SageFsm::GameTable s_ra3Table =
{
	CustomSageRules::RULESET_RA3,
	SageFsm::VARIANT_ANY,								// Red Alert 3 and Uprising
	"Red Alert 3 / Uprising (F1: Idle, Busy, Dead native; M3: MoveOutOfTheWay native; F2: MoveToGoal, the paths native in mode 7)",
	{
		// (F2 part 2) 3 HordeAIStateMachine is built over 7's 810BD0 (80F5F0): the same move rows
		// (F10) the aircraft's: aircraftRoot (1 / 2 / 13 helicopters, 4 / 15 jets, 16 gunship, 14 strafing runs)
		// (S-D) 5 / 6: the structures' own roots (buildStructureRoots; CSE_RA3_STRUCT_ROOT_OLD=1: ROOT's rows)
		// CustomSageEngine (rules 4, M4) 8: the ore mine's own root (buildOreNodeRoot; CSE_RA3_ORENODE_OLD=1: ROOT's rows)
		&PLAIN_ROOT, aircraftRoot( 1 ), aircraftRoot( 2 ), &UNIT_ROOT, aircraftRoot( 4 ), &OFFENSIVE_STRUCTURE_ROOT, &STRUCTURE_ROOT, &UNIT_ROOT,
		&ORE_NODE_ROOT, &s_oreMinerRoot, &s_oreMinerOffensiveRoot, &ROOT, &s_disguiseRoot, aircraftRoot( 13 ), aircraftRoot( 14 ), aircraftRoot( 15 ),	// (12: round 24 D (c))
		aircraftRoot( 16 ),
	},
	&ROOT,															// (no StateMachine given: RA3StateMachine all the same)
	( 1u << SageFsm::SITE_UNIT ) | ( minerOld() ? 0u : 1u << SageFsm::SITE_SUPPLY_TRUCK )	// (F11: the miners)
		| ( aircraftOld() ? 0u : 1u << SageFsm::SITE_JET ),	// (F10: the aircraft)
	&fromGenerals,
	&toGenerals,
	// each stance's idle root (AIUpdateInterface::RA3Stance's order: GUARD, AGGRESSIVE, HOLD_POSITION, HOLD_FIRE)
	{ RA3States::GUARD, RA3States::AGGRESSIVE, RA3States::HOLD_GROUND, RA3States::HOLD_FIRE },
	COMMANDS, (Int)( sizeof(COMMANDS) / sizeof(COMMANDS[0]) ),
	&RA3FsmOrig::s_table,
};

} // namespace (round 24 D (c): ra3DisguiseByMachine is the module's)

/// (rules 4, round 24 D 24.9 (c)) the object's machine is mode 12's Disguise root (RA3DisguiseUpdate.h)
Bool ra3DisguiseByMachine( const Object *obj )
{
	if ( obj == nullptr || disguiseFsmOld() )
		return FALSE;
	AIUpdateInterface *ai = const_cast<Object *>( obj )->getAI();
	const SageMachine *machine = ai ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
	return machine != nullptr && machine->getMode() == 12 && SageFsm::nativeRow( obj, RA3States::HOLD_FIRE );
}

namespace RA3AI
{
/// CustomSageEngine (rules 4, E89 11-29, R42A-2; CSE_RA3_AI_MICRO_STATE_OLD) attackViewBlocker (6A01A0) for the skirmish AI's micromanager
/// (8963A0: RA3AIPlayer.h, RA3AIMicro.cpp)
Bool attackViewBlocked( Object *obj, const Coord3D &from, const Object *target, const Coord3D &to, ObjectID *blocker )
{
	return attackViewBlocker( obj, from, target, to, blocker, true );
}
/// Command & Conquer 3 1.9's cell test (707FEE, E2) for tiberiumViewBlocked below: 697930's order, without its CRUSHABLE_OBSTACLE, HARVESTER
/// and UNPACKING rules; the target's cell's object never blocks; its wall kinds (no
/// object of these games is a WALL_GATE or a WALL_UPGRADE, the two others); WallLine's weaponFlag is the owner's own
/// ATTACK_NEEDS_LINE_OF_SIGHT here
static Int tiberiumCellBlocks( Pathfinder *pathfinder, PathfindCell *from, PathfindCell *to, Int toX, Int toY, void *userData )
{
	WallLine *d = (WallLine *)userData;
	if ( d->skip > 0 )
	{
		--d->skip;
		return 0;
	}
	if ( to == nullptr || to->getType() != PathfindCell::CELL_OBSTACLE )
		return 0;
	const ObjectID id = to->getObstacleID();
	d->hit = id;
	if ( to->isObstaclePresent( d->obj->getID() ) || ( d->victim && to->isObstaclePresent( d->victim->getID() ) ) )
		return 0;
	const ObjectID others[] = { d->victimSlaver, d->container, d->containerOuter, d->slaver };
	for ( const ObjectID other : others )
		if ( other != INVALID_ID && to->isObstaclePresent( other ) )
			return 0;
	if ( to->isObstacleTransparent() )
		return 0;
	if ( d->victimCell && d->victimCell->getObstacleID() != INVALID_ID && to->isObstaclePresent( d->victimCell->getObstacleID() ) )
		return 0;
	const Object *b = id != INVALID_ID ? TheGameLogic->findObjectByID( id ) : nullptr;
	if ( b == nullptr )
		return 1;
	const RA3GameObjectTemplate &bt = RA3GameObjectTemplate::of( b->getTemplate() );
	const Bool wall = b->isKindOf( KINDOF_WALK_ON_TOP_OF_WALL ) || bt.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_WALL_SEGMENT )
		|| bt.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_WALL_HUB );
	if ( !wall )
		return ( !d->over || d->weaponFlag ) ? 1 : 0;
	if ( d->obj->getLayer() != LAYER_GROUND || ( d->victim && d->victim->getLayer() != LAYER_GROUND ) )
		return 0;
	if ( !d->over )
		return 1;
	// over a wall: clear when the place looked at is farther from the cell's corner than the owner, or the target is higher than the wall
	const Real cx = (Real)( toX * PATHFIND_CELL_SIZE ), cy = (Real)( toY * PATHFIND_CELL_SIZE );
	const Coord3D &o = *d->obj->getPosition();
	const Real mine = ( o.x - cx ) * ( o.x - cx ) + ( o.y - cy ) * ( o.y - cy );
	if ( d->victim )
	{
		const Coord3D &t = *d->victim->getPosition();
		if ( ( t.x - cx ) * ( t.x - cx ) + ( t.y - cy ) * ( t.y - cy ) > mine )
			return 0;
		return t.z + losGeomTop( d->victim ) > b->getPosition()->z + losGeomTop( b ) ? 0 : 1;
	}
	const Coord3D &p = d->to;
	return ( p.x - cx ) * ( p.x - cx ) + ( p.y - cy ) * ( p.y - cy ) + p.z * p.z > mine + o.z * o.z ? 0 : 1;
}

/// Command & Conquer 3 1.9's view test (70D0CF, E2; Kane's Wrath 1.2's 739299 is the same code), which its attack path (642A61) asks where
/// Red Alert 3's asks 69FED0. Not by the weapon: only an owner of the KindOf ATTACK_NEEDS_LINE_OF_SIGHT or CAN_SHOOT_OVER_WALLS can be
/// blocked (template +128 bit 29, +13C bit 27; their weapons have no such flag). Then, with a weapon, the terrain from the owner's top to
/// the target's middle (5F50E2) or the place (5CCB9F), and a target well above the ground is seen; LINE_OF_SIGHT_IGNORES_BUILDINGS (+144
/// bit 1): seen; two layers, a bridge's one of them, whose ends at the higher z are on one layer: blocked; then the cells, up to 5 short
/// of the place. Not made: 5EC684's bone of the target, 5EC6D3's lower middle of a structure with the status 53, 7023E3 (a wall's top)
static Bool tiberiumViewBlocked( const Object *obj, const Coord3D &from, const Object *target, const Coord3D &to )
{
	RA3Pathfinder *pathfinder = RA3Pathfinder::get();
	if ( pathfinder == nullptr || !TheAI->getAiData()->m_attackUsesLineOfSight )
		return FALSE;
	const RA3GameObjectTemplate &kinds = RA3GameObjectTemplate::of( obj->getTemplate() );
	const Bool needs = obj->isKindOf( KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT );
	const Bool over = kinds.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CAN_SHOOT_OVER_WALLS );
	if ( !needs && !over )
		return FALSE;
	if ( obj->getCurrentWeapon() != nullptr )
	{
		Coord3D a = from, b = to;
		a.z += losGeomTop( obj );
		if ( target )
			target->getGeometryInfo().getCenterPosition( *target->getPosition(), b );
		if ( !ThePartitionManager->isClearLineOfSightTerrain( nullptr, a, nullptr, b ) )
		{
			if ( losDiag() )	// (CSE_DIAG_LOS: prints only)
				fprintf( stderr, "[los] f%u %u %s -> %u from %.1f %.1f to %.1f %.1f: terrain (1.9)\n", TheGameLogic->getFrame(),
					(unsigned)obj->getID(), obj->getTemplate()->getName().str(), target ? (unsigned)target->getID() : 0u, from.x, from.y, to.x, to.y );
			return TRUE;
		}
		if ( target && target->isSignificantlyAboveTerrain() )
			return FALSE;
	}
	if ( kinds.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_LINE_OF_SIGHT_IGNORES_BUILDINGS ) )
		return FALSE;
	const Int mine = (Int)obj->getLayer();
	const Int his = target ? (Int)target->getLayer() : (Int)LAYER_GROUND;
	if ( target && mine != his && ( ( mine >= 2 && mine <= 15 ) || ( his >= 2 && his <= 15 ) ) )
	{
		Coord3D a = from, b = to;
		a.z = b.z = from.z > to.z ? from.z : to.z;
		if ( TheTerrainLogic->getLayerForDestination( &a ) == TheTerrainLogic->getLayerForDestination( &b ) )
			return TRUE;
	}
	Coord3D back;
	back.x = from.x - to.x;
	back.y = from.y - to.y;
	back.z = from.z - to.z;
	if ( back.x * back.x + back.y * back.y < 0.0001f )
		return FALSE;
	WallLine line;
	line.obj = obj;
	line.victim = target;
	PathfindLayerEnum layer = target ? target->getLayer() : LAYER_GROUND;
	line.victimCell = pathfinder->getCell( layer, &to );
	const Object *container = obj->getContainedBy();
	const Object *outer = container ? container->getContainedBy() : nullptr;
	line.container = container ? container->getID() : INVALID_ID;
	line.containerOuter = outer ? outer->getID() : INVALID_ID;
	line.slaver = losSlaverOf( obj );
	line.victimSlaver = losSlaverOf( target );
	line.blocker = INVALID_ID;
	line.over = over;
	line.weaponFlag = needs;
	line.to = to;
	line.skip = 0;
	if ( obj->getLayer() != LAYER_GROUND )
	{
		line.skip = 3;
		if ( layer == LAYER_GROUND )
			layer = obj->getLayer();
	}
	back.normalize();
	Coord3D end;
	end.x = to.x + back.x * 5.0f;
	end.y = to.y + back.y * 5.0f;
	end.z = to.z + back.z * 5.0f;
	const Bool blocked = pathfinder->ra3CellsAlongLine( from, end, layer, &tiberiumCellBlocks, &line ) != 0;
	if ( blocked && losDiag() )	// (CSE_DIAG_LOS: prints only)
	{
		const Object *h = line.hit != INVALID_ID ? TheGameLogic->findObjectByID( line.hit ) : nullptr;
		fprintf( stderr, "[los] f%u %u %s -> %u from %.1f %.1f to %.1f %.1f: cell of %u %s (1.9)\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), target ? (unsigned)target->getID() : 0u, from.x, from.y, to.x, to.y,
			(unsigned)line.hit, h ? h->getTemplate()->getName().str() : "-" );
	}
	return blocked;
}

/// 804620 (E1) with no slot named: 6F7E20 asks every weapon of the set in turn (7421B0: its masks, then its range from there), then 8044E0 its
/// riders. nearToo: the least range too
Bool weaponsReachFrom( const Object *obj, const Weapon *weapon, const Coord3D &from, const Object *target, const Coord3D &at, Bool nearToo )
{
	if ( !ridersReach( obj, from, target, &at, nearToo ) )
		return false;
	if ( everySlotAsked() )
		return anySlotReaches( obj, nullptr, from, target, &at, nearToo );
	if ( target != nullptr )
		return ( weaponAntiTakes( weapon, target ) && objectInRange( weapon, obj, &from, target ) ) || otherSlotReaches( obj, weapon, target, &from );
	return weaponPointAntiTakes( weapon, &at ) && pointInRange( weapon, obj, &from, &at );
}

/// 813A40 -> 804620 with a slot's number (6DEBF0's record of a turret, E1): that slot's own answer (6F7CE0, vt+52) and nothing else; its riders are
/// asked only with none named. CSE_RA3_SLOT_RIDERS_OLD=1: they are here too
Bool weaponReachesNow( const Object *obj, const Weapon *weapon, const Object *target )
{
	const Coord3D &here = *obj->getPosition();
	return weapon != nullptr && weaponAntiTakes( weapon, target ) && objectInRange( weapon, obj, &here, target ) &&
		( stateOf112( CSE_LOGIC_ENV("CSE_RA3_SLOT_RIDERS_OLD") ) || ridersReach( obj, here, target, nullptr ) );
}

/// 813A40, 813A70 (E1): 804620 from where it is, at an object. As before (CSE_RA3_SPOT_ANY_SLOT_OLD=1): any weapon it has, whatever its masks
Bool weaponsReachNow( const Object *obj, const Object *target )
{
	const Coord3D &here = *obj->getPosition();
	Bool reaches = everySlotAsked() && anySlotReaches( obj, nullptr, here, target, nullptr );
	if ( !everySlotAsked() )
		for ( Int slot = 0; slot < obj->getWeaponSlotCount() && !reaches; ++slot )
		{
			const Weapon *weapon = obj->getWeaponInWeaponSlot( static_cast<WeaponSlotType>(slot) );
			reaches = weapon != nullptr && weapon->isWithinAttackRange( obj, target );
		}
	return reaches && ridersReach( obj, here, target, nullptr );
}

/// 725950 (E1) from where it is, its current weapon alone: what 786C80 asks (747220, 728540), the same test the attack's states go by
Bool weaponInRange( const Object *obj, const Weapon *weapon, const Object *target, const Coord3D &at )
{
	return target != nullptr ? objectInRange( weapon, obj, obj->getPosition(), target ) : pointInRange( weapon, obj, obj->getPosition(), &at );
}

/// RA3Pathfinder::isAttackViewBlockedByObstacle: a unit's own test (6A3DB0 -> 69FED0), without the blocker
Bool unitViewBlocked( const Object *obj, const Coord3D &from, const Object *target, const Coord3D &to )
{
	if ( Sage::tiberiumGame() )
		return tiberiumViewBlocked( obj, from, target, to );
	ObjectID blocker = INVALID_ID;
	return attackViewBlocker( const_cast<Object *>( obj ), from, target, to, &blocker );
}
}

namespace RA3FireRound
{
/// CustomSageEngine (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_AI_FREEZE: R51-05, r51_result_A-cont 4-2 (b): the weapon set asks 759DF0 each
/// frame outside the AI's machine (t51a 11977: every 7D9F10 first, 759DF0 after, E3), so a knocked-down unit's slots ask on while its machine
/// is held: getting up (230) it may fire, E2) the attack roots' own request at the AI's victim (weaponSetFire: the turret's target, the base
/// slot's request), for AIUpdateInterface::update while the machine is held; KNOCK_NOFIRE holds it while the unit is thrown or lies.
/// (E274 12-18, KNOCK_AI_WAKE: R52A-15 = R52-06, E2: pos passed for attack-position root 9 too)
void heldRequest( Object *obj, Object *victim, const Coord3D *pos = nullptr )
{
	weaponSetFire( obj, victim, pos, FALSE );
}

/// 7F7A40, which 79BDE0 asks of a place too (RA3Weapon::ra3ReadyStep)
Bool placeSeen( const Object *obj, const Weapon *weapon, const Coord3D *pos )
{
	return placeInView( obj, weapon, pos );
}

/// CustomSageEngine (rules 4, E192 12-07, FIRE_ROUND) weaponSetFire's second half from the fire round (RA3AIUpdateInterface::ra3RunFireRound)
void fireNow( Object *obj, Object *victim, const Coord3D *pos )
{
	weaponSetFireNow( obj, victim, pos );
}
}

namespace RA3WeaponReach
{
/// (804620, E1) whether one of its weapons that takes the target has it in reach; riders: a carrier's armed riders each, too (8044E0)
Bool ofAny( const Object *obj, const Object *target, Bool riders )
{
	const Coord3D &from = *obj->getPosition();
	return obj->getAI() != nullptr && anySlotReaches( obj, nullptr, from, target, nullptr ) && ( !riders || ridersReach( obj, from, target, nullptr ) );
}
}

namespace RA3LosShot
{
/// CustomSageEngine (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT; CSE_RA3_UNIT_LOS_SHOT_OLD) losShotBlocks for the turret's and the Generals attack
/// states' requests (TurretAI.cpp, AIStates.cpp): TRUE = the view to the object target blocked, no request this frame
Bool blocks( const Object *obj, const Object *victim, const Weapon *weapon )
{
	return losShotBlocks( obj, victim, weapon );
}

/// 719630 (E1), which a chooser asks (836A80, 826310) and one that is IMMOBILE of what it may attack (7AE610 -> 7F7990 without a weapon): worked out
/// anew each time; 6DD370's cells are for the shot and the attack's states. A weapon that needs no line of sight sees everything (7195A0).
/// CSE_RA3_SCAN_VIEW_OLD=1: blocks
Bool sees( const Object *obj, const Object *target )
{
	if ( !stateOf112( CSE_LOGIC_ENV("CSE_RA3_SCAN_VIEW_OLD") ) || !losShotNew() )
		return !losShotBlocks( obj, target, obj->getCurrentWeapon() );
	if ( hookedSeesAll( obj ) )
		return true;
	ObjectID blocker = INVALID_ID;
	return !attackViewBlocker( const_cast<Object *>( obj ), *obj->getPosition(), target, *target->getPosition(), &blocker );
}
}

namespace
{

const char *ra3Name( Int mode, StateID id )
{
	return SageFsm::origName( &s_ra3Table, mode, id );
}

/// the copy above against RA3StateMachine's (once, when the table is registered); the number of differences
Int checkNeutral()
{
	Int bad = 0;
	for ( StateID g = 0; g < GENERALS_STATES; ++g )
	{
		const StateID n = fromGenerals( 0, g );
		// (only numbers that map back: RA3States::toGenerals would write a gap note for others)
		if ( n != RA3States::fromGenerals( g ) || toGenerals( 0, n ) != g || RA3States::toGenerals( n ) != g )
		{
			fprintf( stderr, "[fsm] Red Alert 3 neutral table: AIStateType %u -> %u, RA3StateMachine %u\n", (unsigned)g,
				(unsigned)n, (unsigned)RA3States::fromGenerals( g ) );
			++bad;
		}
	}
	const StateID own[] = { EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, MACHINE_DONE_STATE_ID, INVALID_STATE_ID };
	for ( StateID s : own )
	{
		if ( fromGenerals( 0, s ) != RA3States::fromGenerals( s ) || toGenerals( 0, s ) != RA3States::toGenerals( s ) )
		{
			fprintf( stderr, "[fsm] Red Alert 3 neutral table: machine id %u translated differently\n", (unsigned)s );
			++bad;
		}
	}
	for ( const SageFsm::StateDef &row : ROOT_ROWS )
	{
		if ( row.id != RA3States::fromGenerals( (StateID)row.param ) )
		{
			fprintf( stderr, "[fsm] Red Alert 3 neutral table: row %u is not RA3StateMachine's number for AIStateType %d\n",
				(unsigned)row.id, row.param );
			++bad;
		}
	}
	if ( bad )
		DEBUG_CRASH( ( "the Red Alert 3 neutral table differs from RA3StateMachine in %d places", bad ) );
	return bad;
}

}

//-------------------------------------------------------------------------------------------------
const SageFsm::StateDef *SageFsm::droppedRow( const MachineDef *root, StateID id )
{
	for ( const std::pair<const MachineDef *, StateDef> &dropped : s_droppedRows )
		if ( dropped.first == root && dropped.second.id == id )
			return &dropped.second;
	return nullptr;
}

Bool SageFsm::rowsAreDropped()
{
	return !s_droppedRows.empty();
}

void SageFsm::registerRA3Tables()
{
	checkNeutral();
	buildUnitRoot();
	buildEnterExitRows();	// (F6)
	buildAttackMoveRows();	// (F4)
	buildGuardRows();	// (F5)
	buildGarrisonRows();	// (F9: after F6's 15)
	buildChuteRow();
	addUnitRootRow( COMBINED_ROW );	// (nothing but the combining powers starts it)
	buildPlainRoot();
	buildEnter54Rows();	// (S-C1: after F9's 77; before mode 12 copies UNIT_ROOT)
	buildStanceRows();	// (F8)
	buildFaceRows();	// (06b)
	if ( !specialPower96Old() && !rauAiFsmOld() )
		addUnitRootRow( DO_SPECIAL_POWER_ROW );	// (F7: added before mode 12 & mode 10 copy UNIT_ROOT)
	buildRowsOf112();
	buildDisguiseRoot();	// (round 24 D (c): after UNIT_ROOT is complete)
	if ( !specialPower96Old() && rauAiFsmOld() )
		addUnitRootRow( DO_SPECIAL_POWER_ROW );	// (F7; F4's room in UNIT_ROOT)
	buildOreMinerRoot();	// (F11)
	if ( !rauAiFsmOld() && !aircraftOld() )
		for ( const SageFsm::StateDef &row : JET_ROWS )
			addUnitRootRow( row );	// (RA3JetAIUpdate paired with mode 7 UnitAIStateMachine: BaseSovietSupportBomber)
	buildStructureRoots();	// (S-D)
	buildOreNodeRoot();	// (rules 4, M4)
	buildAircraftRoots();	// (F10)
	registerGame( &s_ra3Table );
}

//-------------------------------------------------------------------------------------------------
/// (8107C0, 710250)
SageChildMachine *SageFsm::makeAbilityMachine( Object *owner, UnsignedInt power )
{
	SageChildMachine *machine = newInstance(SageChildMachine)( owner, &ABILITY_MACHINE );
	machine->setCursor( (Int)power );
	return machine;
}

static RA3DoSpecialPowerState *specialPowerStateOf( const AIUpdateInterface *ai )
{
	SageMachine *root = ai != nullptr ? dynamic_cast<SageMachine *>( const_cast<AIUpdateInterface *>( ai )->getRootStateMachine() ) : nullptr;
	StateID now = INVALID_STATE_ID;
	if ( root == nullptr || root->getPath( &now, 1 ) < 1 || now != (StateID)RA3States::DO_SPECIAL_POWER )
		return nullptr;
	return dynamic_cast<RA3DoSpecialPowerState *>( root->internalGetState( now ) );
}

Bool SageFsm::waitsForPower( const AIUpdateInterface *ai, UnsignedInt power )
{
	const RA3DoSpecialPowerState *state = specialPowerStateOf( ai );
	return state != nullptr && state->getPower() == power;
}

/// (773A60 -> 6D9A80: its reset)
void SageFsm::endWaitForPower( AIUpdateInterface *ai )
{
	if ( RA3DoSpecialPowerState *state = specialPowerStateOf( ai ) )
		state->abilityOver();
	if ( StateMachine *root = ai->getRootStateMachine() )
		root->resetToDefaultState();
}
