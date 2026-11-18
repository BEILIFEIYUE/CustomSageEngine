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

// RA3Orders.h -- OpenCNC: the one entry through which the SAGE games' modules give units AI commands (the four-line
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
// order): nothing changes. GGC_RA3_ORDERS_LOG=1 prints every command given here (frame, object, template, origin,
// command, source), to stderr; it does not change the game.

#pragma once

#include "Lib/BaseType.h"
#include "GameLogic/AI.h"

class AIUpdateInterface;
class Object;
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
/// OpenCNC (Red Alert 3, 2026-11-04): TRUE while the skirmish AI player (RA3AIPlayer / RA3AIStrategy) gives an order here
/// (ORIGIN_AI_PLAYER): AIUpdateInterface::privateMoveToPosition takes its move as an order, not as a state's own move
Bool givingAIPlayerOrder();
/// (rules 4, e21_amove) TRUE while a unit's ability sends it into its range (aiAbilityApproach):
/// AIUpdateInterface::privateMoveToPosition takes that move as an order too (c50: new by default; GGC_RA3_ABILITY_MOVE_OLD=1: not)
Bool givingAbilityApproach();

// the AICommandInterface calls the modules make, one each
void aiIdle(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource);
/// (S3-3) busy: doing nothing, not looking for targets, till another command (an ability's unit in its stages)
void aiBusy(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource);
/// (rules 4, F7: IDA round 22 B 22.4.3, 787EC0 order96 = AI vt+0xDC, AI command 85) its root state 96 when its machine has
/// it native (Red Alert 3's, modes 7 / 3 and the aircraft's): the goal (vt+56, vt+60), the power's id (machine+112), the
/// command's source (AI+0x50), setState(96). FALSE: not there (no SageMachine, no native 96): nothing done
Bool aiDoSpecialPower(AIUpdateInterface *ai, Origin origin, UnsignedInt powerID, Object *goal, CommandSourceType cmdSource);
void aiMoveToPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource);
/// (rules 4, e21_amove) a unit's ability (ORIGIN_ABILITY) sending it into its range: aiMoveToPosition with givingAbilityApproach
void aiAbilityApproach(AIUpdateInterface *ai, const Coord3D *pos, CommandSourceType cmdSource);
void aiMoveToAndEvacuate(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource);
void aiAttackObject(AIUpdateInterface *ai, Origin origin, Object *victim, Int maxShotsToFire, CommandSourceType cmdSource);
void aiAttackMoveToPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, Int maxShotsToFire,
	CommandSourceType cmdSource);
void aiHunt(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource);
void aiEnter(AIUpdateInterface *ai, Origin origin, Object *obj, CommandSourceType cmdSource);
void aiExit(AIUpdateInterface *ai, Origin origin, Object *objectToExit, CommandSourceType cmdSource);
void aiExitInstantly(AIUpdateInterface *ai, Origin origin, Object *objectToExit, CommandSourceType cmdSource);
void aiEvacuate(AIUpdateInterface *ai, Origin origin, Bool exposeStealthUnits, CommandSourceType cmdSource);
void aiGuardPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, GuardMode guardMode,
	CommandSourceType cmdSource);
void aiFacePosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource);

/// OpenCNC (rules 4, the AI timing package; IDA round 33 R33-12 (2), r33_results_B_p2.md 3-2 / 3-4, E2 + E3 t19m3) the
/// skirmish AI player's unit orders (ORIGIN_AI_PLAYER) are not carried out when given: the original's SkirmishAI puts a
/// GameMessage on [CE2FC0] (880E90 -> 600150 / 600320) and the next frame's command segment runs it after the players'
/// commands ([CE2FBC]; 4F23E0 from 4F862C), so its path request goes into that frame's first batch after the players'.
/// Ours: each such order kept, in the order given, and carried out by runAIPlayerOrders (GameLogic::update, after
/// processCommandList, before the first batch); a unit or a target gone by then: dropped. Rules 4 only (a rules-4 game,
/// Pathfinder::ra3Rules4Game); GGC_RA3_AI_ORDERLIST_OLD=1: at once, as before. STAND-IN: only the unit orders given here
/// wait (the AI player's production, building and powers go at once; the original's message types 516 / 518 / 522 / 556 ...
/// not known); no AIGroup (the original's 501 select + 532 move, its group helpers 82AD10 / 82B180): unit by unit
Bool aiOrderListOn();
/// carries out the AI players' waiting orders in the order given, then empties the list
void runAIPlayerOrders();
/// empties the list (a game's reset)
void clearAIPlayerOrders();
/// a player's waiting orders into its CRC (RA3AIPlayer::crc): nothing at all when it has none or the list is off
void crcAIPlayerOrders(Xfer *xfer, Int playerIndex);
/// STAND-IN (R33-12 3-2-4, E2: AIHuntTactic 8C8E60 -> 571F60, cmd 69 into a transport, given in segment 5 itself, not
/// through [CE2FC0]; our transport lift's boarding (RA3AIPlayer::boardLifted) taken for it, the correspondence not
/// checked): while one lives, the AI player's orders go at once
struct AIOrderNow
{
	AIOrderNow();
	~AIOrderNow();
};

}
