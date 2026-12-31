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

// RA3Orders.h -- CustomSageEngine: the one entry through which the SAGE games' modules give units AI commands (the four-line
// plan, S2).
//
// Red Alert 3's (and C&C 3's) skirmish AI, abilities, effects, powers, drones, attachments and squads command units
// directly: aiIdle to stop a unit for an ability, aiMoveToPosition to send a drone home, aiAttackObject for a squad
// member... Generals' AI state machine only sees an ordinary command. The original Red Alert 3 does most of these
// differently (a command state machine per kind of order, an ability's fixed sequence of states, stored commands that come
// back when an ability ends; IDA round 11, batch 1). So every such command goes through here, saying who gives it
// (Origin), and S3 changes what each origin does in one place.
//
// For now each function makes exactly the call it replaces (same AICommandInterface method, same arguments, same
// order): nothing changes. CSE_RA3_ORDERS_LOG=1 prints every command given here (frame, object, template, origin,
// command, source), to stderr; it does not change the game.

#pragma once

#include "Lib/BaseType.h"
#include "GameLogic/AI.h"

#include <vector>

class AIUpdateInterface;
class Object;
class Player;
class RA3SpecialPowerModule;
class RA3UpgradeTemplate;
class ThingTemplate;	// (S-C2)
class Xfer;

namespace RA3Orders
{

/// who gives the command
enum Origin
{
	ORIGIN_AI_PLAYER = 0,	///< the skirmish AI player (RA3AIStrategy, RA3AIMicro, RA3AIEmergency, RA3AIPowers): a player's order
	ORIGIN_ABILITY,			///< the unit's own ability, or its transport's (RA3SpecialAbilityUpdate, RA3MovementAbilityUpdate,
							///< RA3ShieldSphereUpdate, RA3TimeBeltUpdate, RA3DisguiseUpdate, RA3SelfProjectileUpdate,
							///< RA3EjectPassengersUpdate)
	ORIGIN_EFFECT,			///< something done to the unit (RA3Chrono, RA3LiftObjectUpdate, RA3GrapplingHookUpdate,
							///< RA3MagneticEffectUpdate, CC3TemporaryOwnerSpecialPower)
	ORIGIN_POWER,			///< a player power or superweapon (RA3PlayerPowers, RA3Superweapons)
	ORIGIN_ATTACH,			///< attaching to / riding on another object (RA3AttachUpdate)
	ORIGIN_SLAVE,			///< drones and their master (RA3Drones)
	ORIGIN_SQUAD,			///< C&C 3 squads (CC3Horde, CC3Combine)
	ORIGIN_TRANSPORT,		///< C&C 3 transport powers (CC3TransportPowers)
	ORIGIN_COUNT
};

const char *originName(Origin origin);

/// (IDA round 13, 13.5) TRUE while a module gives its own order here (an ability, an effect, a power, attaching, drones,
/// a C&C 3 transport power): not one of the unit's commands, so AIUpdateInterface does not take it as its current
/// command (the AI player's and a squad's orders are)
Bool givingModuleOrder();
/// TRUE while the computer's order to use a power is carried out: that waits for its unit (81D5E0), what else starts a power does not
Bool givingPowerOrder();
/// (S-B = SM-04 W-3a step 1) TRUE while the drones give their own order here (ORIGIN_SLAVE: RA3Drones): the orders the
/// repeated-command filter drops in its first step (AIUpdateInterface::ra3DupDrops)
Bool givingSlaveOrder();
/// TRUE while a unit's ability gives it an order (ORIGIN_ABILITY), but not its approach, which is no command (73F6E0)
Bool givingAbilityOrder();
/// While one is there, an order given is one of those the original builds and hands to 787500 (54B0A0, 571D90 and the like): 6EFC50 looks at
/// it, and it is the unit's last command. CSE_RA3_DUPCMD_SITES_OLD=1: not
class AsCommand
{
public:
	AsCommand();
	~AsCommand();
	AsCommand( const AsCommand & ) = delete;
	AsCommand &operator=( const AsCommand & ) = delete;
};
Bool givingCommand();
/// While one is there, an order is CustomSageEngine's own means, and none of the original's
class NoCommand
{
public:
	NoCommand();
	~NoCommand();
	NoCommand( const NoCommand & ) = delete;
	NoCommand &operator=( const NoCommand & ) = delete;
};
Bool givingAttachOrSlaveOrder();
/// CustomSageEngine (Red Alert 3, 2026-11-04): TRUE while the skirmish AI player (RA3AIPlayer / RA3AIStrategy) gives an order here
/// (ORIGIN_AI_PLAYER): AIUpdateInterface::privateMoveToPosition takes its move as an order, not as a state's own move
Bool givingAIPlayerOrder();
/// (rules 4, e21_amove) TRUE while a unit's ability sends it into its range (aiAbilityApproach):
/// AIUpdateInterface::privateMoveToPosition takes that move as an order too (c50: new by default; CSE_RA3_ABILITY_MOVE_OLD=1: not)
Bool givingAbilityApproach();
/// CustomSageEngine (rules 4, E218-SPOT 12-08, 10'-c SPOT124: 81F990 sets the ability machine's +124 = 0 when 81F800 found a spot, 609A70 copies it
/// into the move child, E1) TRUE while a unit's ability sends it to its approach spot (aiAbilityApproachSpot): RA3FsmTable's 1 gives its
/// move child CHILD_NO_PICK (the goal claimed where it is, not moved)
Bool givingAbilitySpot();

// the AICommandInterface calls the modules make, one each
void aiIdle(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource);
/// (S3-3) busy: doing nothing, not looking for targets, till another command (an ability's unit in its stages)
void aiBusy(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource);
/// (rules 4, F7: IDA round 22 B 22.4.3, 787EC0 order96 = AI vt+0xDC, AI command 85) its root state 96 when its machine has
/// it native (Red Alert 3's, modes 7 / 3 and the aircraft's): the goal (vt+56, vt+60), the power's id (machine+112), the
/// command's source (AI+0x50), setState(96). FALSE: not there (no SageMachine, no native 96): nothing done
Bool aiDoSpecialPower(AIUpdateInterface *ai, Origin origin, UnsignedInt powerID, Object *goal, CommandSourceType cmdSource);
void aiMoveToPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource);
/// CustomSageEngine (rules 4, E269 12-16, the fifth cycle's no. 5: RAM_MOVE_OBJECT; R52A-5: 71B320 command 1 with a target object, source 2) a
/// module's move to an object (the ram's; its caller makes the object the AI's ignored one first): AICommandInterface::aiMoveToObject
void aiMoveToObject(AIUpdateInterface *ai, Origin origin, Object *obj, CommandSourceType cmdSource);
/// (rules 4, e21_amove) a unit's ability (ORIGIN_ABILITY) sending it into its range: aiMoveToPosition with givingAbilityApproach
void aiAbilityApproach(AIUpdateInterface *ai, const Coord3D *pos, CommandSourceType cmdSource);
/// (rules 4, E218-SPOT 12-08, SPOT124) aiAbilityApproach to its approach spot, with givingAbilitySpot
void aiAbilityApproachSpot(AIUpdateInterface *ai, const Coord3D *spot, CommandSourceType cmdSource);
void aiMoveToAndEvacuate(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource);
void aiAttackObject(AIUpdateInterface *ai, Origin origin, Object *victim, Int maxShotsToFire, CommandSourceType cmdSource);
void aiAttackMoveToPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, Int maxShotsToFire,
	CommandSourceType cmdSource);
void aiHuntOld(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource);
/// the computer's orders to several units at once, as a player's messages: 532 a move, 556 a move in formation to face an angle, 528 getting in
void aiGroupMove(const std::vector<ObjectID> &units, const Coord3D &to, const Player *by);
/// 556; attack: fighting on the way; formation: the selection template (RA3Formation), -1: the one for so many. No units: those the player selected last (aiSelected, or an order to a group), as a message without a 501 before it
void aiGroupForm(const std::vector<ObjectID> &units, const Coord3D &to, Real facing, const Player *by, Bool attack = FALSE, Int formation = -1);
void aiSelected(const std::vector<ObjectID> &units, const Player *by);		///< 501 by itself
void aiGroupAttack(const std::vector<ObjectID> &units, const Object *target, const Player *by);	///< 525
void aiGroupCollect(const std::vector<ObjectID> &units, const Object *crate, const Player *by);	///< 529: they go and fetch it
void aiGroupReverse(const std::vector<ObjectID> &units, const Coord3D &to, const Player *by);	///< 566: there backwards
void aiGroupStop(const std::vector<ObjectID> &units, const Player *by);		///< 538
void aiGroupDock(const std::vector<ObjectID> &units, const Object *dock, const Player *by);	///< 530, 584
void aiGroupEnter(const std::vector<ObjectID> &units, const Object *target, const Player *by);
void aiEnter(AIUpdateInterface *ai, Origin origin, Object *obj, CommandSourceType cmdSource);
void aiExit(AIUpdateInterface *ai, Origin origin, Object *objectToExit, CommandSourceType cmdSource);
void aiExitInstantly(AIUpdateInterface *ai, Origin origin, Object *objectToExit, CommandSourceType cmdSource);
void aiEvacuate(AIUpdateInterface *ai, Origin origin, Bool exposeStealthUnits, CommandSourceType cmdSource);
void aiGuardPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, GuardMode guardMode,
	CommandSourceType cmdSource);
void aiFacePosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource);

/// CustomSageEngine (rules 4, the AI timing package; IDA round 33 R33-12 (2), r33_results_B_p2.md 3-2 / 3-4, E2 + E3 t19m3) the
/// skirmish AI player's unit orders (ORIGIN_AI_PLAYER) are not carried out when given: the original's SkirmishAI puts a
/// GameMessage on [CE2FC0] (880E90 -> 600150 / 600320) and the next frame's command segment runs it after the players'
/// commands ([CE2FBC]; 4F23E0 from 4F862C), so its path request goes into that frame's first batch after the players'.
/// Ours: each such order kept, in the order given, and carried out by runAIPlayerOrders (GameLogic::update, after
/// processCommandList, before the first batch); a unit or a target gone by then: dropped. Rules 4 only (a rules-4 game,
/// RA3Pathfinder::ra3Rules4Game); CSE_RA3_AI_ORDERLIST_OLD=1: at once, as before. (Its other messages, 4F23E0,
/// E1: 515 / 516 upgrades, 517 / 518 units, 519 to 521 buildings, 510 to 513 and 562 powers wait here too: aiOtherListOn, aiPowerListOn; its orders to
/// several units, 501 and then 532, 556, 525, 528, 530, 538: the aiGroup functions)
Bool aiOrderListOn();
/// carries out the AI players' waiting orders in the order given, then empties the list
void runAIPlayerOrders();
/// empties the list (a game's reset)
void clearAIPlayerOrders();
/// a player's waiting orders into its CRC (RA3AIPlayer::crc): nothing at all when it has none or the list is off
void crcAIPlayerOrders(Xfer *xfer, Int playerIndex);
/// (the AI timing continuation, item 1; the user's t33c-new, r33_E3_t33c_new.md 1-5, E3: cmd 69 in segment 5 0 times, the
/// AI's transport loading 501 + 528 -> the next frame's segment 1 -> cmd 61) the transport boarding goes through the list as
/// every other AI order. CSE_RA3_AI_BOARDNOW_OLD=1: at once, as 3515d0a7c (R33-12 3-2-4's exception, shown wrong); rules 4
/// only (a rules-4 game)
Bool aiBoardNowOld();
/// while one made with TRUE lives, the AI player's orders go at once (only for CSE_RA3_AI_BOARDNOW_OLD=1 now)
struct AIOrderNow
{
	explicit AIOrderNow(Bool on = TRUE);
	~AIOrderNow();
	Bool m_on;
};
/// (the AI timing continuation, item 2; t33c-new 1-6, E3: the source goes by the command's kind, not by human or computer:
/// 532 / 556 move, 525 attack, 528 enter, 524 exit all 0; 510 / 512 abilities, 521 placing a building 2) the list's
/// orders run with the player's source (CMD_FROM_PLAYER) instead of CMD_FROM_AI. Every case of 4F23E0 that tells units gives them 0, whoever's
/// message it is (E1: 82B180, 82AD10, 82A740, 82AA10, 82CB60, 82CE80, 82CFC0, 82D110, 82C830, 82C320, the attack move with the moves). None of its
/// cases tells anybody to move and evacuate (commands 3 and 4), to hunt, to be busy or to face: those are ours. The AI's orders get the player's
/// result where the source is asked, and they call off an ability going on as a
/// player's command does (AIUpdate's S3-3, RA3SpecialAbilityUpdate::onCommand; e6v2c: 110 times in an ai6v6 game, ai2's
/// Sputnik unpacking), right only with aiPowerListOn (the abilities in the list in the order given, not before the moves
/// decided ahead of them). CSE_RA3_AI_SOURCE_OLD=1: CMD_FROM_AI, as 3515d0a7c; rules 4 only (a rules-4 game)
/// (SM-18; r34 R34-45, E1) 787500's two branches by source (6D9920 for the sources 0 / 1 / 3, 7562A0 for 0 only; see the
/// note in AIUpdateInterface::aiDoCommand) change nothing here: we have neither the pending root machine nor combined units
Bool aiSourceOld();
/// (the AI timing continuation, item 2b; the coordinator 11-18 after e6v2c; t33c-new 1-6, E3: the original's abilities
/// 510 / 512 are GameMessages as the moves are, run in the next frame's segment 1 in the order made, source 2) the AI
/// player's special power orders (a unit's ability, a nanocore's / an MCV's / an expander's unpacking, packing up a yard,
/// its own powers: what RA3AI* gave by doSpecialPower / AtObject / AtLocation) wait in the list too, in the order given
/// among its unit orders: a move decided before an ability no longer calls the ability off a frame later (e6v2c: 36 of 110
/// in an ai6v6 game, both in ai2). Carried out as before (the module's call; the ability's own commands CMD_FROM_AI,
/// ORIGIN_ABILITY); its object or target gone by then: dropped. (81D5E0, E1) one not ready, or whose unit takes no orders, waits as at the head of its
/// unit's chain (RA3Orders.cpp powerWaits). Rules 4 with the list on;
/// CSE_RA3_AI_POWERLIST_OLD=1: at once, as 3515d0a7c
Bool aiPowerListOn();
/// the AI player's power orders (aiPowerListOn: kept; otherwise the module's call at once)
void aiPlayerPower(Object *obj, RA3SpecialPowerModule *spm, UnsignedInt commandOptions);
void aiPlayerPowerAtObject(Object *obj, RA3SpecialPowerModule *spm, Object *target, UnsignedInt commandOptions);
void aiPlayerPowerAtLocation(Object *obj, RA3SpecialPowerModule *spm, const Coord3D *pos, Real angle,
	UnsignedInt commandOptions);
/// CustomSageEngine (rules 4, E149 12-05, the computer package: claude_docs/aipkg_1205.md; 8A5670's 562 for NumTargets > 1, E1) the AI player's
/// power at more places than one (the sweep's two): kept as one order (aiPowerListOn); checked as the original's 562 (only 83FA00's
/// part when CSE_RA3_SP_MULTIPOINT_OLD is not 1); all of them to the power (doSpecialPowerAtPoints) when the path line is on
/// (CSE_RA3_SWEEP_PATHLINE_OLD not 1), else at the first, as before
void aiPlayerPowerAtLocations(Object *obj, RA3SpecialPowerModule *spm, const Coord3D *points, Int count,
	UnsignedInt commandOptions);
/// (rules 4, E149 12-05) a Red Alert 3 game of rules 4, CSE_RA3_AI_SWEEP_TWOPOINT_OLD and CSE_RA3_AI_PLAYERPOWER_SPOT_OLD not 1: the
/// computer sends the sweep's two places, and SWP12's exception (SpecialPowerModule::s_ra3FromAI: one place made as before) is not set
Bool aiSweepTwoPointOn();
/// (the AI timing continuation, item 5; the coordinator 11-18; E3 r33_E3_t33c_new_p3.md 3-2: the original's computer gave
/// its two unpacking vehicles no other command at all while and after they unpacked, only the same unpack again every 3
/// frames, till cmd 50) the AI player gives no unit order (move, attack, enter, crushing, dodging: none of the list's
/// kinds) to a unit that unpacks into a building (RA3AI::unpacksOf: an MCV, an expander, a nanocore) while that ability
/// goes on, or while its unpack waits in the list: dropped, not kept (e6v2c: 74 of 110 ability call-offs in an ai6v6 game
/// were such orders to MCVs unpacking: crushing, dodging). Open: where the original's computer passes over such a unit was not found (its messages'
/// makers, 883210, 896980, 8BA820, 8BC2C0, do not ask; whoever picks the units before them was not read); the other abilities are not held. Rules 4 with
/// the list on; CSE_RA3_AI_DEPLOYBUSY_OLD=1: given, as 3515d0a7c
Bool aiDeployBusyOn();
/// (S-C2 = SM-06; the user's t33c-new and t33cE, E3: the original's computer's production, upgrades, building and
/// placing a building (its messages 515 / 517 / 519 / 552 / 590, and 521 -> cmd 5 with source 2) are GameMessages on
/// [CE2FC0] as its unit orders, run in the next frame's segment 1 in the order made) the AI player's production orders
/// wait in the list too, in the order given among its unit orders: a unit or an upgrade at a factory, a building
/// started at a construction yard, a built one put down or cancelled. Kept only when the call's own checks pass now
/// (TheBuildAssistant's canMakeUnit; the upgrade's; the yard's whyNot / whyNotHere, with what already waits): the AI
/// takes it as done then (its spending, its notes); the call itself runs from the list; its producer gone or dead, or
/// the call failing by then: dropped. While one waits, the AI's own checks count its producer busy and its thing on
/// the way (aiPendingAt / aiPendingQueued / aiPendingThingAt). (The check now stands for the call's result: what the original's computer
/// notes between giving and running was not read.)
/// selling, the repair switch, rally points and the sciences still go at once (no message seen for them); the miner's
/// wake too. Rules 4 with the list on (aiOrderListOn); CSE_RA3_AI_OTHERLIST_OLD=1: at once, as before
Bool aiOtherListOn();
/// (S-C2) ProductionUpdateInterface::queueCreateUnit at the factory with a new production id, or kept: TRUE for either
Bool aiQueueUnit(Object *factory, const ThingTemplate *t);
/// (S-C2) RA3ProductionUpdate::queueRA3Upgrade at the building, or kept: TRUE for either
Bool aiQueueUpgrade(Object *building, const RA3UpgradeTemplate *u);
/// (S-C2) RA3ConstructionQueue::start at the yard, or kept: nullptr for either, else why not
/// (paidLater: the whole price need not be there, it is paid as it is built)
const char *aiYardStart(Object *yard, const ThingTemplate *t, Bool paidLater = FALSE);
/// (S-C2) RA3ConstructionQueue::place of the built one at the yard, or kept: nullptr for either, else why not
const char *aiYardPlace(Object *yard, const ThingTemplate *t, const Coord3D &pos, Real angle);
/// (S-C2) RA3ConstructionQueue::cancel at the yard, or kept
void aiYardCancel(Object *yard, const ThingTemplate *t);
/// (S-C2) how many of the list's production orders wait for this producer (t: only those of that thing)
Int aiPendingAt(const Object *producer, const ThingTemplate *t = nullptr);
/// (S-C2) how many units and upgrades wait in the list for this producer's ProductionUpdate queue
Int aiPendingQueued(const Object *producer);
/// (S-C2) the n-th thing (from 0) a unit or a start order waiting for this producer makes (yardOnly: buildings started
/// only); nullptr past the last
const ThingTemplate *aiPendingThingAt(const Object *producer, Int n, Bool yardOnly = FALSE);

}
