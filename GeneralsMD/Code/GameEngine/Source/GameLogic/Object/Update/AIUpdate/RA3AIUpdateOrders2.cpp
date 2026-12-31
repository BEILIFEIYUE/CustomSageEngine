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

// FILE: RA3AIUpdateOrders2.cpp
// Desc: what each order does to a Red Alert 3 unit's root machine. Red Alert 3 1.12: 787500 (the AI's command entry) calls
//       a slot of the AI's table C48670 for each command; each clears the root (its vt+56), sets the goal, notes the source
//       (AI+80) and sets the state (vt+32). The slot and the function are at each body.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/RA3Team.h"

#include "Common/ActionManager.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3NotifyWhenAttackingBehavior.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/SageStateMachine.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
/// the original's way, unless its switch is at 1
static Bool asOriginal( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// the same, not for Command & Conquer 3's games: not read there
static Bool asRA3( const char *old )
{
	return asOriginal(old) && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/// (76D9D0, 76DBA0, 76DC60, 76DD10: AI+400 and AI+1082 are 0 again) it is not blocked any more
/// CSE_RA3_ORD_BLOCKED_OLD=1: the push's count goes on till the next path
void RA3AIUpdateInterface::clearBlocked()
{
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	if (asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_BLOCKED_OLD")))
	{
		m_ra3Push.blockCount = 0;
		m_ra3Push.blockedMark = FALSE;
	}
}

/// (76DC60, 76DD10, 755E20, 755F10, 6D9630: AI+784 and AI+976, the last one run AI+880 too, are -1) no command is kept to be given back
/// CSE_RA3_ORD_SLOTS_OLD=1: they stay
void RA3AIUpdateInterface::dropKeptCommands( Bool lastToo )
{
	if (!asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_SLOTS_OLD")) || !ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()))
		return;
	m_ra3HasStored = FALSE;
	m_ra3RestorePending = FALSE;
	m_ra3KeptWhileIgnoring = FALSE;
	m_ra3KeptPower = nullptr;
	m_ra3Has976 = FALSE;
	if (lastToo)
	{
		m_ra3HasCurrent = FALSE;
		m_ra3CurrentPending = FALSE;
	}
}

/// (6F7C60, else 6F7C10, E1) the weapon an attack order means: the one in use, or the first slot's.
/// CSE_RA3_ORD_WEAPON_OLD=1: the one in use alone
static Weapon *weaponOfOrder( Object *obj )
{
	Weapon *weapon = obj->getCurrentWeapon();
	return weapon != nullptr || !asRA3(CSE_LOGIC_ENV("CSE_RA3_ORD_WEAPON_OLD")) ? weapon : obj->getWeaponInWeaponSlot(PRIMARY_WEAPON);
}

/// (weapon+36) after the state is set: entering it sets them back
void RA3AIUpdateInterface::setMaxShots( Int maxShotsToFire )
{
	if (Weapon *weapon = weaponOfOrder(getObject()))
		weapon->setMaxShotCount(maxShotsToFire);
}

//-------------------------------------------------------------------------------------------------
/// (717410, E1) an order to go somewhere: not for an IMMOBILE one, nor a disabled one (its command is kept: aiDoCommand). Its third
/// test, a SIEGE_TOWER that is DEPLOYED, is not here: no object of the data is a SIEGE_TOWER
Bool RA3AIUpdateInterface::mayBeSent() const
{
	return getObject()->isMobile();
}

/// command 62 (76DF00, E1): may it be sent; the root cleared; the crate its goal; it is not blocked any more; whose order; state 55. FALSE
/// too where the machine has no such state. CSE_RA3_COLLECT_BLOCKED_OLD=1: as blocked as it was
Bool RA3AIUpdateInterface::collect( Object *crate, CommandSourceType cmdSource )
{
	SageMachine *root = dynamic_cast<SageMachine *>( getStateMachine() );
	if (crate == nullptr || !mayBeSent() || root == nullptr || !root->isNative( RA3States::MOVE_TO_AND_COLLECT ))
		return FALSE;
	root->clear();
	root->setGoalObject( crate );
	if (Sage::isRedAlert3Family() && asOriginal(CSE_LOGIC_ENV("CSE_RA3_COLLECT_BLOCKED_OLD")))
		clearBlocked();
	setLastCommandSource( cmdSource );
	root->enterGameState( RA3States::MOVE_TO_AND_COLLECT );
	return TRUE;
}

/// command 42: 7220E0 (E1): may it be sent; the root cleared; whose order; what it runs from its goal; state 19. FALSE where the machine has no such state
Bool RA3AIUpdateInterface::ra3PanicFrom( Object *from, CommandSourceType cmdSource )
{
	SageMachine *root = dynamic_cast<SageMachine *>( getStateMachine() );
	if (from == nullptr || !mayBeSent() || isAiInDeadState() || root == nullptr || !root->isNative( RA3States::MOVE_AWAY_PANIC ))
		return FALSE;
	root->clear();
	setLastCommandSource( cmdSource );
	root->setGoalObject( from );
	root->enterGameState( RA3States::MOVE_AWAY_PANIC );
	return TRUE;
}

/// command 0x59: 6F0050 (E2): the root cleared; whose order; state 107. FALSE where the machine has no such state
Bool RA3AIUpdateInterface::ra3ComeDownByChute( CommandSourceType cmdSource )
{
	SageMachine *root = dynamic_cast<SageMachine *>( getStateMachine() );
	if (root == nullptr || !root->isNative( RA3States::PARACHUTE_TO_GROUND ))
		return FALSE;
	root->clear();
	setLastCommandSource( cmdSource );
	root->enterGameState( RA3States::PARACHUTE_TO_GROUND );
	wakeUpNow();
	return TRUE;
}

Bool RA3AIUpdateInterface::ra3HasChuteState() const
{
	const SageMachine *root = dynamic_cast<const SageMachine *>( getStateMachine() );
	return root != nullptr && root->isNative( RA3States::PARACHUTE_TO_GROUND );
}

Bool RA3AIUpdateInterface::ra3UnderChute() const
{
	return ra3HasChuteState() && getStateMachine()->getCurrentStateID() == RA3States::PARACHUTE_TO_GROUND;
}

/// (717410, then template +192 bit 26) an order to stay about a place: not for a PROJECTILE either
Bool RA3AIUpdateInterface::mayBePosted() const
{
	return mayBeSent() && !getObject()->isKindOf(KINDOF_PROJECTILE);
}

/// (76E690, 76EA80: +1137 bit 3, which 79E800 and 6FC1A0 set by the map's extent, E2) one off the map takes no order to attack
/// CSE_RA3_ORD_OFFMAP_OLD=1: it does
Bool RA3AIUpdateInterface::offMapForAttack() const
{
	return getObject()->isOffMap() && asRA3(CSE_LOGIC_ENV("CSE_RA3_ORD_OFFMAP_OLD"));
}

/// the end of every order: AI+80 its source, then the root's state (its vt+32)
void RA3AIUpdateInterface::startRoot( AIStateType state, CommandSourceType cmdSource )
{
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(state);
}

/// (717480, E1: 831880 for the AI's own target, 6F8A20 for each weapon slot's turret) they aim at it before the attack's state begins
void RA3AIUpdateInterface::giveTarget( Object *victim )
{
	if (getCurrentVictim() != victim || RA3TargetRecord::on())
		setCurrentVictim(victim);
	const WhichTurretType turret = getWhichTurretForCurWeapon();
	if (turret != TURRET_INVALID)
		setTurretTargetObject(turret, victim, FALSE);
	ra3SetSlotTurretTargets(victim, FALSE);
	if (victim == nullptr)
		ra3ForgetShots();
}

//-------------------------------------------------------------------------------------------------
/** command 0: +88, 76D9D0 (E1): may it be sent; the root cleared (vt+56); the goal (70CBA0); AI+400 and AI+1082 0; AI+80; state 1. Its
	first step, the place it stood at to the locomotor's +12, is not here: 79C930 alone reads that, for CanMoveBackward, which no
	locomotor of the data has. Its end facing (command 0x4A) is setRA3FinalFacing's; its sound (76D930) the control's */
void RA3AIUpdateInterface::privateMoveToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (!mayBeSent())
		return;
	// a move of a module's or of its own states' is an order as any other (787500: one that comes while the root runs waits: ra3KeepsForNow).
	// CSE_RA3_ORD_RUNNING_KEEP_OLD=1: one inside its own update is a temporary move for 20 seconds, as an ability's
	// way to its target still is (the original's has a machine of its own for it); CSE_RA3_ORD_AIMOVE_OLD=1: every one of a busy
	// unit's modules is
	const Bool fromItself = cmdSource == CMD_FROM_AI && !isIdle() && !isNewOrderFromAI();
	const Bool temporary = fromItself && ((m_isInUpdate && (!ra3OwnMovesKept() || RA3Orders::givingAbilityApproach())) || !asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_AIMOVE_OLD")));
	if (!temporary)
		getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	clearBlocked();
	if (temporary)
		getStateMachine()->setTemporaryState(AI_MOVE_TO, LOGICFRAMES_PER_SECOND * 20);
	else
		startRoot(AI_MOVE_TO, cmdSource);
}

/// command 1: +100, 76DBA0 (E1): not a dead AI (AI+1086); the object and where it is; AI+400 and AI+1082 0; state 1
void RA3AIUpdateInterface::privateMoveToObject( Object *obj, CommandSourceType cmdSource )
{
	if (isAiInDeadState() || !mayBeSent())
		return;
	AIStateMachine *root = getStateMachine();
	root->clear();
	root->setGoalObject(obj);
	if (obj != nullptr)
		root->setGoalPosition(obj->getPosition());
	clearBlocked();
	startRoot(AI_MOVE_TO, cmdSource);
}

/// command 2: +144, 721CC0 (E1): no goal object, the goal (70CBA0), state 27; the blocked count goes on
void RA3AIUpdateInterface::privateTightenToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (!mayBeSent())
		return;
	AIStateMachine *root = getStateMachine();
	root->clear();
	root->setGoalObject(nullptr);
	setGoalPositionClipped(pos, cmdSource);
	startRoot(AI_MOVE_AND_TIGHTEN, cmdSource);
}

/// commands 3 and 4: +116, 76DC60, state 28; +120, 76DD10, state 29 (E1; alike but for the state): as command 0, then no command is kept
/// (787500 notes this one as the last run after it). No payload module is asked first
void RA3AIUpdateInterface::goThenUnload( const Coord3D *pos, AIStateType state, CommandSourceType cmdSource )
{
	if (!mayBeSent())
		return;
	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	clearBlocked();
	startRoot(state, cmdSource);
	dropKeptCommands(FALSE);
}

void RA3AIUpdateInterface::privateMoveToAndEvacuate( const Coord3D *pos, CommandSourceType cmdSource )
{
	goThenUnload(pos, AI_MOVE_AND_EVACUATE, cmdSource);
}

void RA3AIUpdateInterface::privateMoveToAndEvacuateAndExit( const Coord3D *pos, CommandSourceType cmdSource )
{
	goThenUnload(pos, AI_MOVE_AND_EVACUATE_AND_EXIT, cmdSource);
}

//-------------------------------------------------------------------------------------------------
/** along a waypoint path (E1): may it be sent; the root cleared; its waypoint (root+128, 7F0330); AI+80; the state. Those of one alone
	(76E020, 76E0D0) first take it out of its formation (Object+1112 = 0), those of a team (76E140, 76E1A0) do not.
	CSE_RA3_ORD_WAYFORM_OLD=1: it stays in it */
void RA3AIUpdateInterface::startAlong( const Waypoint *way, AIStateType state, CommandSourceType cmdSource, Bool leavesFormation )
{
	if (!mayBeSent())
		return;
	if (leavesFormation && asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_WAYFORM_OLD")))
		getObject()->setFormationID(NO_FORMATION_ID);
	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint(way);
	startRoot(state, cmdSource);
}

/// command 6: +148, 76E020, state 3
void RA3AIUpdateInterface::privateFollowWaypointPath( const Waypoint *way, CommandSourceType cmdSource )
{
	startAlong(way, AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, cmdSource, TRUE);
}

/// command 0x2E: +156, 76E0D0, state 5
void RA3AIUpdateInterface::privateFollowWaypointPathExact( const Waypoint *way, CommandSourceType cmdSource )
{
	startAlong(way, AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT, cmdSource, TRUE);
}

/// command 7: +152, 76E140, state 2
void RA3AIUpdateInterface::privateFollowWaypointPathAsTeam( const Waypoint *way, CommandSourceType cmdSource )
{
	startAlong(way, AI_FOLLOW_WAYPOINT_PATH_AS_TEAM, cmdSource, FALSE);
}

/// command 0x2F: +160, 76E1A0, state 4
void RA3AIUpdateInterface::privateFollowWaypointPathAsTeamExact( const Waypoint *way, CommandSourceType cmdSource )
{
	startAlong(way, AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT, cmdSource, FALSE);
}

/// commands 9 and 10: +164, 76E3C0 (E1): may it be sent; the root cleared; the last point its goal; the points (root+88, 614BA0); AI+80;
/// what it goes through, or nothing (AI+384); state 6, or 7 out of a factory
void RA3AIUpdateInterface::privateFollowPath( std::vector<Coord3D> *path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction )
{
	if (!mayBeSent())
		return;
	AIStateMachine *root = getStateMachine();
	root->clear();
	if (const size_t points = path->size())
	{
		const Coord3D last = (*path)[points - 1];
		root->setGoalPosition(&last);
	}
	root->setGoalPath(path);
	ignoreObstacleID(ignoreObject != nullptr ? ignoreObject->getID() : INVALID_ID);
	startRoot(exitProduction ? AI_FOLLOW_EXITPRODUCTION_PATH : AI_FOLLOW_PATH, cmdSource);
}

/// command 36: +172, 76E5A0, state 59
void RA3AIUpdateInterface::privateAttackFollowPath( std::vector<Coord3D> *path, CommandSourceType cmdSource )
{
	if (!mayBeSent() || path->empty() || !canAttackFollowPath())
		return;
	getStateMachine()->clear();
	const Coord3D goal = path->back();
	getStateMachine()->setGoalPosition(&goal);
	getStateMachine()->setGoalPath(path);
	setLastCommandSource(cmdSource);
	ignoreObstacle(nullptr);
	static_cast<SageMachine *>(getStateMachine())->enterGameState(RA3States::ATTACKMOVE_FOLLOW_PATH_AS_TEAM);
}

Bool RA3AIUpdateInterface::canAttackFollowPath() const
{
	const SageMachine *root = dynamic_cast<const SageMachine *>(getStateMachine());
	return root != nullptr && root->rowFor(RA3States::ATTACKMOVE_FOLLOW_PATH_AS_TEAM) != nullptr &&
		root->isNative(RA3States::ATTACKMOVE_FOLLOW_PATH_AS_TEAM);
}

/** command 0x31: +176, 76E200 (E1): under way when it moves (755BD0) or waits for a path (AI+1072), and is not on guard (root 16). Under
	way on a path (6, the temporary state first) that has points: this one after the last, unless it is the same (617F30). Under way else:
	from its point (root+44) on to this one: 0 0 0, the corner of the map, for one on its way to attack or to enter something. Not under way: to this one alone.
	The path by +164, source and all. 82A0F0 makes the command, for 833E80 with its +4 set, and only message 535 sets that (4F3A30, E2). Nothing in the program was
	found to post 535 (recordings have the waypoint key as the order chain's mode 1). Ours posts it in waypoint mode, which the screen has only with the chain off
	(RA3Plan::chainMode), and by game.addWaypoint
	CSE_RA3_ORD_APPEND_OLD=1: one on guard is under way as any other */
void RA3AIUpdateInterface::privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource )
{
	AIStateMachine *root = getStateMachine();
	const Bool guards = getCurrentStateID() == AI_GUARD && asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_APPEND_OLD"));
	const Bool underWay = !guards && (isMoving() || isWaitingForPath());
	if (underWay && getAIStateType() == AI_FOLLOW_PATH && root->getGoalPathSize() > 0)
	{
		root->addToGoalPath(pos);
		return;
	}
	std::vector<Coord3D> points;
	if (underWay)
		points.push_back(*SageStateKernel::point(*root));
	points.push_back(*pos);
	privateFollowPath(&points, nullptr, cmdSource, FALSE);
}

//-------------------------------------------------------------------------------------------------
/** command 11: +180, 76E690 (E1): a target, and on the map; the weapon in use, noted before the state changes it; the root cleared; the
	target to the AI and its turrets at once unless the AI itself says so (717480; with that too for one combined with another, AI+1296);
	the goal; AI+80; state 10; the shots to that weapon; its friends told (NotifyWhenAttackingBehavior, 72CD70).
	CSE_RA3_ORD_TARGET_OLD=1: they aim when the state begins. CSE_RA3_ORD_SHOTS_OLD=1: the shots to the weapon the state chose.
	CSE_RA3_ORD_NOTIFY_OLD=1: the friends hear of it at that module's next update.
	Not here: its return while a machine waits to replace the root (AI+64), which nothing sets; nor the object's +1168 put to 0, the one an attack
	on a team keeps to (8361E0): the whole program writes nothing but 0 there (its making, 76E690, 7F10C0, 8361E0, E2) */
void RA3AIUpdateInterface::privateAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (victim == nullptr || offMapForAttack())
		return;
	Object *obj = getObject();
	Weapon *weapon = weaponOfOrder(obj);
	AIStateMachine *root = getStateMachine();
	root->clear();
	if ((cmdSource != CMD_FROM_AI || m_combineParent != INVALID_ID) && asRA3(CSE_LOGIC_ENV("CSE_RA3_ORD_TARGET_OLD")))
		giveTarget(victim);
	root->setGoalObject(victim);
	startRoot(AI_ATTACK_OBJECT, cmdSource);
	if (!asRA3(CSE_LOGIC_ENV("CSE_RA3_ORD_SHOTS_OLD")))
		setMaxShots(maxShotsToFire);
	else if (weapon != nullptr)
		weapon->setMaxShotCount(maxShotsToFire);
	if (asRA3(CSE_LOGIC_ENV("CSE_RA3_ORD_NOTIFY_OLD")))
		RA3NotifyWhenAttackingBehavior::onAttackOrder(obj);
}

/// command 12: +196, 76E840 (E1): a target; the root cleared; the goal; AI+80; state 11; the shots
void RA3AIUpdateInterface::privateForceAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (victim == nullptr)
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(victim);
	startRoot(AI_FORCE_ATTACK_OBJECT, cmdSource);
	setMaxShots(maxShotsToFire);
}

/// command 0x42: +336, 7224B0 (E1): a target; the root cleared; the goal object, then the place it goes back to (70CBA0); AI+80; state
/// 60; the shots
void RA3AIUpdateInterface::privateGuardRetaliate( Object *victim, const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (victim == nullptr)
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(victim);
	setGoalPositionClipped(pos, cmdSource);
	startRoot(AI_GUARD_RETALIATE, cmdSource);
	setMaxShots(maxShotsToFire);
}

/// command 13: +200, 76E8C0 (E1): the root cleared; the team's squad (root+132, 836150); AI+80; state 22; the shots
void RA3AIUpdateInterface::privateAttackTeam( const Team *team, Int maxShotsToFire, CommandSourceType cmdSource )
{
	getStateMachine()->clear();
	getStateMachine()->setGoalTeam(team);
	startRoot(AI_ATTACK_SQUAD, cmdSource);
	setMaxShots(maxShotsToFire);
}

/** command 14: +208, 76EA80 (E1): one off the map does not take it.
	A weapon with a ContinueAttackRange (+144 above 0): the nearest it may attack within that of the place, a hidden one too (status 29
	meanwhile), is attacked instead (command 11, the same source); none: one shot at the place.
	One that must touch (+324) with no way there (6AF940): a place within 100 it can go to (866350).
	Then, unless it attacks that very place already (state 9, each coordinate within 0.0001): the root cleared, its path dropped
	(6EFA70), the goal (70CBA0), AI+80, state 9, no goal object, the shots.
	CSE_RA3_ORD_ATKPOS_OLD=1: it begins again */
void RA3AIUpdateInterface::privateAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (offMapForAttack())
		return;
	Object *obj = getObject();
	Coord3D at = *pos;
	if (const Weapon *weapon = weaponOfOrder(obj))
	{
		const Real reach = weapon->getContinueAttackRange();
		if (reach > 0.0f)
		{
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IGNORING_STEALTH));
			PartitionFilterSameMapStatus sameMap(obj);
			PartitionFilterPossibleToAttack attackable(ATTACK_NEW_TARGET, obj, cmdSource);
			PartitionFilter *filters[] = { &attackable, &sameMap, nullptr };
			Object *victim = ThePartitionManager->getClosestObject(&at, reach, FROM_CENTER_2D, filters);
			obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IGNORING_STEALTH));
			if (victim != nullptr)
			{
				attackVictimNearPosition(victim, maxShotsToFire, cmdSource);
				return;
			}
			maxShotsToFire = 1;
		}
		if (weapon->isContactWeapon() && !isPathAvailable(&at))
		{
			FindPositionOptions around;
			around.sourceToPathToDest = obj;
			around.minRadius = 0.0f;
			around.maxRadius = 100.0f;
			Coord3D spot;
			if (ThePartitionManager->findPositionAround(&at, &around, &spot))
				at = spot;
		}
	}
	AIStateMachine *root = getStateMachine();
	if (getCurrentStateID() == AI_ATTACK_POSITION && asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_ATKPOS_OLD")))
	{
		const Real same = 0.0001f;
		const Coord3D *now = root->getGoalPosition();
		if (fabs(now->x - at.x) <= same && fabs(now->y - at.y) <= same && fabs(now->z - at.z) <= same)
			return;
	}
	root->clear();
	destroyPath();
	setGoalPositionClipped(&at, cmdSource);
	if (RA3TargetRecord *chooser = ra3TargetRecord())
		chooser->givePlace(at);
	startRoot(AI_ATTACK_POSITION, cmdSource);
	root->setGoalObject(nullptr);
	chooseWeaponForPosition(cmdSource);
	setMaxShots(maxShotsToFire);
}

/// command 15: 6D3B30, +96, 76EDD0 (E1): not a dead AI; the root cleared; the goal (70CBA0); AI+80; state 33; the shots; the script engine
/// notes it for its player (598E40, event 0). CSE_RA3_ORD_AMOVE_NOTE_OLD=1: noted when it does not take the order too
void RA3AIUpdateInterface::privateAttackMoveToPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	const Bool takes = !isAiInDeadState() && mayBeSent();
	if (takes || !asRA3(CSE_LOGIC_ENV("CSE_RA3_ORD_AMOVE_NOTE_OLD")))
		RA3Scripts::noteAttackMoveOrder(getObject()->getControllingPlayer());
	if (!takes)
		return;
	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	startRoot(AI_ATTACK_MOVE_TO, cmdSource);
	setMaxShots(maxShotsToFire);
}

/// commands 16 and 17: +216, 76EF60 (E1): not a dead AI; along the waypoints, state 34, or 35 as a team; the shots
void RA3AIUpdateInterface::privateAttackFollowWaypointPath( const Waypoint *way, Int maxShotsToFire, Bool asTeam, CommandSourceType cmdSource )
{
	if (isAiInDeadState() || !mayBeSent())
		return;
	startAlong(way, asTeam ? AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM : AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS, cmdSource, FALSE);
	setMaxShots(maxShotsToFire);
}

/// command 0x22: +344, 76F000 (E1): not a projectile; the area (AI+116); the root cleared; AI+80; state 31
void RA3AIUpdateInterface::privateAttackArea( const PolygonTrigger *areaToGuard, CommandSourceType cmdSource )
{
	if (!mayBePosted())
		return;
	m_areaToGuard = areaToGuard;
	getStateMachine()->clear();
	startRoot(AI_ATTACK_AREA, cmdSource);
}

//-------------------------------------------------------------------------------------------------
/// command 0x14: +240, 721D20: command 0x16 (enter) when it may
void RA3AIUpdateInterface::privateGetHealed( Object *healDepot, CommandSourceType cmdSource )
{
	if (TheActionManager->canGetHealedAt(getObject(), healDepot, cmdSource))
		aiEnter(healDepot, cmdSource);
}

/// command 0x15: +244, 721D60: command 0x17 (dock) when it may
void RA3AIUpdateInterface::privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource )
{
	if (TheActionManager->canGetRepairedAt(getObject(), repairDepot, cmdSource))
		aiDock(repairDepot, cmdSource);
}

/** commands 0x19 and 0x39 (E1): out of that one, or of the one it is in (744E70); in none: nothing. The root cleared, that one the goal,
	AI+80, the state; no command is kept to be given back (CSE_RA3_ORD_EXIT_KEPT_OLD=1: they stay). 755E20's way for a squad (its contain's
	+132) is not here: what the data gives a HordeContain, the cranes and the Assault Destroyer, is in nothing else */
void RA3AIUpdateInterface::startExit( Object *from, AIStateType state, CommandSourceType cmdSource )
{
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(from);
	startRoot(state, cmdSource);
	if (asRA3(CSE_LOGIC_ENV("CSE_RA3_ORD_EXIT_KEPT_OLD")))
		dropKeptCommands(FALSE);
}

/** command 0x52: +420, 6D97D0 (E1; E3: r31's trace, given in the frame it is taken in): the root cleared, AI+80, state 77; no command is kept to be given back. An
	order but an AI's own lets go of its targets first (787500: 717480 with none) */
void RA3AIUpdateInterface::ra3Garrison( CommandSourceType cmdSource )
{
	SageMachine *root = dynamic_cast<SageMachine *>( getStateMachine() );
	if (root == nullptr || root->isLocked() || !root->isNative( RA3States::GARRISONED ) || getObject()->isEffectivelyDead())
		return;
	if (ra3KeepGarrison( cmdSource ))
		return;
	if (cmdSource != CMD_FROM_AI)
	{
		setCurrentVictim(nullptr);
		ra3ForgetShots();
	}
	root->clear();
	setLastCommandSource(cmdSource);
	root->enterGameState( RA3States::GARRISONED );
	dropKeptCommands(TRUE);
}

/// command 0x19: +284, 755E20, state 38: what it gets out of is seen as it is (753BB0: its SpecialDisguiseUpdate)
/// CSE_RA3_ORD_EXITDISG_OLD=1: it keeps its disguise
void RA3AIUpdateInterface::privateExit( Object *objectToExit, CommandSourceType cmdSource )
{
	Object *from = objectToExit != nullptr ? objectToExit : getObject()->getContainedBy();
	if (from == nullptr || (subduedHoldsPassengers() && from->isDisabledByType(DISABLED_SUBDUED)))
		return;
	if (asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_EXITDISG_OLD")))
	{
		RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of(from);
		if (disguise != nullptr && disguise->isDisguised())
			disguise->ra3Undisguise();
	}
	startExit(from, AI_EXIT, cmdSource);
}

/// command 0x39: +296, 755F10, state 51
void RA3AIUpdateInterface::privateExitInstantly( Object *objectToExit, CommandSourceType cmdSource )
{
	Object *from = objectToExit != nullptr ? objectToExit : getObject()->getContainedBy();
	if (from != nullptr && !(subduedHoldsPassengers() && from->isDisabledByType(DISABLED_SUBDUED)))
		startExit(from, AI_EXIT_INSTANTLY, cmdSource);
}

/// command 0x1A: +312, 721F70: its contain's +144 (they are seen) and +136 (all out)
void RA3AIUpdateInterface::privateEvacuate( Int exposeStealthUnits, CommandSourceType cmdSource )
{
	if (getObject()->isDisabledByType(DISABLED_SUBDUED) && subduedHoldsPassengers())
		return;
	// (54B0A0: command 5 with the same source) it stops first, whoever says so and whatever it does. Not inside its own update: the
	// original's state 28 gives 0x1A while the root runs, so it is kept till 28 is over, and 108 (7EEB10) does not come here at
	// all. CSE_RA3_AIR_EVACUATE_STOPS_OLD=1: not an aircraft (one that flies is told command 3 and does not come here: RA3JetAIUpdate::aiDoCommand).
	// CSE_RA3_ORD_EVACIDLE_OLD=1: the player's order stops an attack, nothing else
	const Bool flier = getRA3JetAIUpdate() != nullptr && !( asRA3( CSE_LOGIC_ENV("CSE_RA3_AIR_EVACUATE_STOPS_OLD") ) && RA3JetAIUpdate::ra3TakesCommandsAs112() );
	const Bool stops = !m_isInUpdate && !flier && asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_EVACIDLE_OLD"));
	if (!stops && cmdSource == CMD_FROM_PLAYER && isAttacking() && evacuationStopsAttack())
		privateIdle(cmdSource);
	ContainModuleInterface *contain = getObject()->getContain();
	if (contain == nullptr)
		return;
	if (exposeStealthUnits)
		contain->markAllPassengersDetected();
	if (stops && !RA3StrafeAreaUpdate::ra3IgnoresIdle(getObject()))
		privateIdle(cmdSource);
	contain->orderAllPassengersToExit(cmdSource, FALSE);
}

//-------------------------------------------------------------------------------------------------
/** command 0x1D: +324, 722160 (E1): not a projectile. A place is guarded: the second of the two kinds of target (AI+92) while that is
	NONE, else the first (AI+88). A player's place off the map: the nearest on its edge (the terrain's +60). The place (AI+96), how (AI+84);
	the root cleared, AI+80, state 16 */
void RA3AIUpdateInterface::privateGuardPosition( const Coord3D *pos, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (!mayBePosted())
		return;
	m_guardTargetType[m_guardTargetType[1] == GUARDTARGET_NONE ? 1 : 0] = GUARDTARGET_LOCATION;
	Coord3D place = *pos;
	if (cmdSource == CMD_FROM_PLAYER)
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		if (place.x <= map.lo.x || map.hi.x <= place.x || place.y <= map.lo.y || map.hi.y <= place.y)
			place = TheTerrainLogic->findClosestEdgePoint(&place);
	}
	m_locationToGuard = place;
	m_guardMode = guardMode;
	getStateMachine()->clear();
	startRoot(AI_GUARD, cmdSource);
}

/// command 0x20: guardArea (+340, 7223C0, state 79) is the one that runs (aiDoCommand); this only with that one's switch at 1
void RA3AIUpdateInterface::privateGuardArea( const PolygonTrigger *areaToGuard, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile() || getObject()->isKindOf(KINDOF_PROJECTILE))
		return;
	m_guardTargetType[m_guardTargetType[1] == GUARDTARGET_NONE ? 1 : 0] = GUARDTARGET_AREA;
	m_areaToGuard = areaToGuard;
	m_guardMode = guardMode;
	Coord3D centre;
	m_areaToGuard->getCenterPoint(&centre);
	m_locationToGuard = centre;
	m_objectToGuard = INVALID_ID;
	getStateMachine()->clear();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_GUARD);
}

/// command 0x33: +320, 722280 (E1): not a projectile; how (AI+84); the root cleared; AI+80; state 24
void RA3AIUpdateInterface::privateGuardTunnelNetwork( GuardMode guardMode, CommandSourceType cmdSource )
{
	if (!mayBePosted())
		return;
	m_guardMode = guardMode;
	getStateMachine()->clear();
	startRoot(AI_GUARD_TUNNEL_NETWORK, cmdSource);
}

//-------------------------------------------------------------------------------------------------
/** commands 0x25 (+348, 7219D0) and 0x26 (+352, 721A50), E1: the root cleared; AI+80; the angle to the point as the order is given (root,
	601890; ours the state's own, of a point that does not move: the same); state 37. An object is not followed, a point not moved into
	the map. CSE_RA3_ORD_FACE_OLD=1: an object followed (36), a point moved into the map */
void RA3AIUpdateInterface::privateFacePosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (!mayBeSent())
		return;
	getStateMachine()->clear();
	if (asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_FACE_OLD")))
		getStateMachine()->setGoalPosition(pos);
	else
	{
		setGoalPositionClipped(pos, cmdSource);
		clearBlocked();
	}
	startRoot(AI_FACE_POSITION, cmdSource);
}

void RA3AIUpdateInterface::privateFaceObject( Object *target, CommandSourceType cmdSource )
{
	if (asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_FACE_OLD")))
	{
		if (target != nullptr)
			privateFacePosition(target->getPosition(), cmdSource);
		return;
	}
	if (!mayBeSent())
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(target);
	clearBlocked();
	startRoot(AI_FACE_OBJECT, cmdSource);
}

/// command 0x27: +372, 721FE0, state 17 (E1)
void RA3AIUpdateInterface::privateWander( const Waypoint *way, CommandSourceType cmdSource )
{
	startAlong(way, AI_WANDER, cmdSource, FALSE);
}

/// command 0x28: +376, 722020, state 41 (E1): may it be sent; the root cleared; AI+80
void RA3AIUpdateInterface::privateWanderInPlace( CommandSourceType cmdSource )
{
	if (!mayBeSent())
		return;
	getStateMachine()->clear();
	startRoot(AI_WANDER_IN_PLACE, cmdSource);
}

/// command 0x29: +384, 7220A0, state 18 (E1)
void RA3AIUpdateInterface::privatePanic( const Waypoint *way, CommandSourceType cmdSource )
{
	startAlong(way, AI_PANIC, cmdSource, FALSE);
}

/// command 0x2D without frames: +392, 6F0310, state 42 (E1; with frames a temporary one: ra3BusyFor)
void RA3AIUpdateInterface::privateBusy( CommandSourceType cmdSource )
{
	getStateMachine()->clear();
	startRoot(AI_BUSY, cmdSource);
}

//-------------------------------------------------------------------------------------------------
/** +492, 7A9A90 (E1): put in a team, it does what the first of the others does that has an AI and is not HELD; none: it goes on with what it
	does. Its set 0, the root cleared, no waypoint. That one idle (its AI's +520): to where it is (command 0, source 2). Else that one's goal
	object, or its goal, source 2, and the root's state set to its own number, which the clearing has made none (999999): the original's
	bug, kept: the machine's first state. CSE_RA3_ORD_JOIN_OLD=1: alone, it stops */
void RA3AIUpdateInterface::joinTeam()
{
	if (isAiInDeadState() || !mayBeSent())
		return;
	Object *example = nullptr;
	for (Object *member : RA3Team::membersInOrder( getObject()->getTeam() ))
		if (example == nullptr && member != getObject() && member->getAI() != nullptr && !member->isDisabledByType(DISABLED_HELD))
			example = member;
	if (example == nullptr && asOriginal(CSE_LOGIC_ENV("CSE_RA3_ORD_JOIN_OLD")))
		return;
	AIStateMachine *root = getStateMachine();
	chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	root->clear();
	root->setGoalWaypoint(nullptr);
	if (example == nullptr)
		return;
	AIUpdateInterface *its = example->getAI();
	if (its->isIdle())
	{
		aiMoveToPosition(example->getPosition(), CMD_FROM_AI);
		return;
	}
	if (Object *goal = its->getGoalObject())
		root->setGoalObject(goal);
	else
		root->setGoalPosition(SageStateKernel::point(*its->getRootStateMachine()));
	const StateID none = getCurrentStateID();
	setLastCommandSource(CMD_FROM_AI);
	root->setState(none);
}

/** +544, 6D9630 (E1): out of what it is in by this path: the lock off (root+120), the points, state 7 as a temporary one for 10 seconds, the
	lock on again if it was; no command is kept, nor the last one run */
void RA3AIUpdateInterface::doQuickExit( std::vector<Coord3D> *path )
{
	AIStateMachine *root = getStateMachine();
	const Bool wasLocked = root->isLocked();
	root->unlock();
	root->setGoalPath(path);
	root->setTemporaryState(AI_FOLLOW_EXITPRODUCTION_PATH, LOGICFRAMES_PER_SECOND * 10);
	if (wasLocked)
		root->lock("Relocking in doQuickExit.");
	dropKeptCommands(TRUE);
}

//-------------------------------------------------------------------------------------------------
// Commands 0x12 and 0x13 (+232, +236): an AI has nothing there (6D8CF0) but the dozer's (6ED970, 6D83F0). The rest are no
// commands of 787500's: rappelling, dropping from a helicopter, a button's, a railed transport's, hacking, all out at once.
// 0x1C (+316, 76F080) is ProneUpdate's, and no object has one.
//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::privateRepair( Object *, CommandSourceType ) { }
void RA3AIUpdateInterface::privateResumeConstruction( Object *, CommandSourceType ) { }
void RA3AIUpdateInterface::privateEvacuateInstantly( Int, CommandSourceType ) { }
void RA3AIUpdateInterface::privateExecuteRailedTransport( CommandSourceType ) { }
void RA3AIUpdateInterface::privateGoProne( const DamageInfo *, CommandSourceType ) { }
void RA3AIUpdateInterface::privateHackInternet( CommandSourceType ) { }
void RA3AIUpdateInterface::privateRappelInto( Object *, const Coord3D &, CommandSourceType ) { }
void RA3AIUpdateInterface::privateCombatDrop( Object *, const Coord3D &, CommandSourceType ) { }
void RA3AIUpdateInterface::privateCommandButton( const CommandButton *, CommandSourceType ) { }
void RA3AIUpdateInterface::privateCommandButtonPosition( const CommandButton *, const Coord3D *, CommandSourceType ) { }
void RA3AIUpdateInterface::privateCommandButtonObject( const CommandButton *, Object *, CommandSourceType ) { }
