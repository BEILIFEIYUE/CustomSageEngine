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

#include "Common/ActionManager.h"
#include "Common/LogicSwitch.h"
#include "Common/Team.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3StateMachine.h"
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
/// (76D9D0, 76DBA0, 76DC60, 76DD10: AI+400 and AI+1082 are 0 again) it is not blocked any more
/// GGC_RA3_ORD_BLOCKED_OLD=1: the push's count goes on till the next path
void RA3AIUpdateInterface::clearBlocked()
{
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	if (asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_BLOCKED_OLD")))
	{
		m_ra3Push.blockCount = 0;
		m_ra3Push.blockedMark = FALSE;
	}
}

/// (76DC60, 76DD10, 6D9630: AI+784 and AI+976, the last one run AI+880 too, are -1) no command is kept to be given back
/// GGC_RA3_ORD_SLOTS_OLD=1: they stay
void RA3AIUpdateInterface::dropKeptCommands( Bool lastToo )
{
	if (!asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_SLOTS_OLD")) || !ra3StoredCommandsOn() || !RA3StateMachine::usedFor(getObject()))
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

/// (76E690 and the other attacks: 6F7C60 / 6F7C10, weapon+36) after the state is set: entering it sets them back
void RA3AIUpdateInterface::setMaxShots( Int maxShotsToFire )
{
	if (Weapon *weapon = getObject()->getCurrentWeapon())
		weapon->setMaxShotCount(maxShotsToFire);
}

//-------------------------------------------------------------------------------------------------
/// command 0: +88, 76D9D0, state 1
void RA3AIUpdateInterface::privateMoveToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile())
		return;
	// (76D9D0) a module's move is an order as any other, whatever the unit does. Not one given inside this unit's own update: a
	// temporary one for 20 seconds, as before (the original keeps a command given while the root runs, 787500 machine+121, and
	// gives it at the next update: not here yet). GGC_RA3_ORD_AIMOVE_OLD=1: every such move of a busy unit is a temporary one
	if (!isIdle() && cmdSource == CMD_FROM_AI && !isNewOrderFromAI() &&
		(m_isInUpdate || !asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_AIMOVE_OLD"))))
	{
		setGoalPositionClipped(pos, cmdSource);
		clearBlocked();
		getStateMachine()->setTemporaryState(AI_MOVE_TO, LOGICFRAMES_PER_SECOND * 20);
		return;
	}
	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	clearBlocked();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_MOVE_TO);
}

/// command 1: +100, 76DBA0, state 1
void RA3AIUpdateInterface::privateMoveToObject( Object *obj, CommandSourceType cmdSource )
{
	if (m_isAiDead || !getObject()->isMobile())
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(obj);
	clearBlocked();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_MOVE_TO);
}

/// command 2: +144, 721CC0, state 27
void RA3AIUpdateInterface::privateTightenToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile())
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(nullptr);
	setGoalPositionClipped(pos, cmdSource);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_MOVE_AND_TIGHTEN);
}

/// command 3: +116, 76DC60, state 28
void RA3AIUpdateInterface::privateMoveToAndEvacuate( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile())
		return;
	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	clearBlocked();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_MOVE_AND_EVACUATE);
	dropKeptCommands(FALSE);	// (787500 notes this one as the last run after it)
}

/// command 4: +120, 76DD10, state 29 (no payload module is asked first)
void RA3AIUpdateInterface::privateMoveToAndEvacuateAndExit( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile())
		return;
	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	clearBlocked();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_MOVE_AND_EVACUATE_AND_EXIT);
	dropKeptCommands(FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::enterWaypointState( const Waypoint *way, CommandSourceType cmdSource, AIStateType state )
{
	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint(way);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(state);
}

/// command 6: +148, 76E020, state 3; it leaves its formation (Object+1112 = 0), as with 0x2E, not with the team's 7 and 0x2F
/// GGC_RA3_ORD_WAYFORM_OLD=1: it stays in it
void RA3AIUpdateInterface::privateFollowWaypointPath( const Waypoint *way, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile())
		return;
	if (asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_WAYFORM_OLD")))
		getObject()->setFormationID(NO_FORMATION_ID);
	enterWaypointState(way, cmdSource, AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS);
}

/// command 0x2E: +156, 76E0D0, state 5
void RA3AIUpdateInterface::privateFollowWaypointPathExact( const Waypoint *way, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile())
		return;
	if (asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_WAYFORM_OLD")))
		getObject()->setFormationID(NO_FORMATION_ID);
	enterWaypointState(way, cmdSource, AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT);
}

/// command 7: +152, 76E140, state 2
void RA3AIUpdateInterface::privateFollowWaypointPathAsTeam( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile())
		enterWaypointState(way, cmdSource, AI_FOLLOW_WAYPOINT_PATH_AS_TEAM);
}

/// command 0x2F: +160, 76E1A0, state 4
void RA3AIUpdateInterface::privateFollowWaypointPathAsTeamExact( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile())
		enterWaypointState(way, cmdSource, AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT);
}

/// commands 9 and 10: +164, 76E3C0, state 6, or 7 out of a factory
void RA3AIUpdateInterface::privateFollowPath( std::vector<Coord3D> *path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction )
{
	if (!getObject()->isMobile())
		return;
	getStateMachine()->clear();
	if (!path->empty())
	{
		const Coord3D goal = path->back();
		getStateMachine()->setGoalPosition(&goal);
	}
	getStateMachine()->setGoalPath(path);
	setLastCommandSource(cmdSource);
	ignoreObstacle(ignoreObject);
	getStateMachine()->setState(exitProduction ? AI_FOLLOW_EXITPRODUCTION_PATH : AI_FOLLOW_PATH);
}

/// command 36: +172, 76E5A0, state 59
void RA3AIUpdateInterface::privateAttackFollowPath( std::vector<Coord3D> *path, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile() || path->empty() || !canAttackFollowPath())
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

/// command 0x31: +176, 76E200: one more point (617F30: not the last one again), or a new path (+164)
void RA3AIUpdateInterface::privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource )
{
	// (one on guard, root 16, is not under way: it goes to the new point only) GGC_RA3_ORD_APPEND_OLD=1: as any other
	const Bool underWay = (isMoving() || isWaitingForPath()) &&
		!(getCurrentStateID() == AI_GUARD && asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_APPEND_OLD")));
	if (underWay && getAIStateType() == AI_FOLLOW_PATH && getStateMachine()->getGoalPathSize() > 0)
	{
		getStateMachine()->addToGoalPath(pos);
		return;
	}
	std::vector<Coord3D> path;
	if (underWay)
		path.push_back(*getGoalPosition());
	path.push_back(*pos);
	privateFollowPath(&path, nullptr, cmdSource, FALSE);
}

//-------------------------------------------------------------------------------------------------
/// command 11: +180, 76E690, state 10
void RA3AIUpdateInterface::privateAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (victim == nullptr)
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(victim);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_ATTACK_OBJECT);
	setMaxShots(maxShotsToFire);
}

/// command 12: +196, 76E840, state 11
void RA3AIUpdateInterface::privateForceAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (victim == nullptr)
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(victim);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_FORCE_ATTACK_OBJECT);
	setMaxShots(maxShotsToFire);
}

/// command 0x42: +336, 7224B0, state 60
void RA3AIUpdateInterface::privateGuardRetaliate( Object *victim, const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (victim == nullptr)
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(victim);
	setGoalPositionClipped(pos, cmdSource);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_GUARD_RETALIATE);
	setMaxShots(maxShotsToFire);
}

/// command 13: +200, 76E8C0, state 22
void RA3AIUpdateInterface::privateAttackTeam( const Team *team, Int maxShotsToFire, CommandSourceType cmdSource )
{
	getStateMachine()->clear();
	getStateMachine()->setGoalTeam(team);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_ATTACK_SQUAD);
	setMaxShots(maxShotsToFire);
}

/// command 14: +208, 76EA80, state 9
void RA3AIUpdateInterface::privateAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	Object *obj = getObject();
	Coord3D at = *pos;
	const Weapon *weapon = obj->getCurrentWeapon();
	const Real continueRange = weapon != nullptr ? weapon->getContinueAttackRange() : 0.0f;
	if (continueRange > 0.0f)
	{
		// (weapon template +144) what is near that place first, a hidden one too (status 29); none: one shot at the place
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IGNORING_STEALTH));
		PartitionFilterPossibleToAttack filterAttack(ATTACK_NEW_TARGET, obj, cmdSource);
		PartitionFilterSameMapStatus filterMapStatus(obj);
		PartitionFilter *filters[] = { &filterAttack, &filterMapStatus, nullptr };
		Object *victim = ThePartitionManager->getClosestObject(&at, continueRange, FROM_CENTER_2D, filters);
		obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IGNORING_STEALTH));
		if (victim != nullptr)
		{
			attackVictimNearPosition(victim, maxShotsToFire, cmdSource);
			return;
		}
		maxShotsToFire = 1;
	}
	// (template +324, 6AF940, 866350) a weapon that must touch, and no way there: a place within 100 it can go to
	if (weapon != nullptr && weapon->isContactWeapon() && !isPathAvailable(&at))
	{
		FindPositionOptions options;
		options.minRadius = 0.0f;
		options.maxRadius = 100.0f;
		options.sourceToPathToDest = obj;
		Coord3D spot;
		if (ThePartitionManager->findPositionAround(&at, &options, &spot))
			at = spot;
	}
	// it attacks that very place already: it goes on. GGC_RA3_ORD_ATKPOS_OLD=1: it begins again
	if (getCurrentStateID() == AI_ATTACK_POSITION && asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_ATKPOS_OLD")))
	{
		const Coord3D *now = getStateMachine()->getGoalPosition();
		if (fabs(now->x - at.x) <= 0.0001f && fabs(now->y - at.y) <= 0.0001f && fabs(now->z - at.z) <= 0.0001f)
			return;
	}
	getStateMachine()->clear();
	destroyPath();
	setGoalPositionClipped(&at, cmdSource);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_ATTACK_POSITION);
	getStateMachine()->setGoalObject(nullptr);
	chooseWeaponForPosition(cmdSource);
	setMaxShots(maxShotsToFire);
}

/// command 15: 6D3B30, +96, 76EDD0, state 33
void RA3AIUpdateInterface::privateAttackMoveToPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (m_isAiDead || !getObject()->isMobile())
		return;
	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_ATTACK_MOVE_TO);
	setMaxShots(maxShotsToFire);
}

/// commands 16 and 17: +216, 76EF60, state 34, or 35 as a team
void RA3AIUpdateInterface::privateAttackFollowWaypointPath( const Waypoint *way, Int maxShotsToFire, Bool asTeam, CommandSourceType cmdSource )
{
	if (m_isAiDead || !getObject()->isMobile())
		return;
	enterWaypointState(way, cmdSource, asTeam ? AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM : AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS);
	setMaxShots(maxShotsToFire);
}

/// command 0x22: +344, 76F000, state 31
void RA3AIUpdateInterface::privateAttackArea( const PolygonTrigger *areaToGuard, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile() || getObject()->isKindOf(KINDOF_PROJECTILE))
		return;
	m_areaToGuard = areaToGuard;
	getStateMachine()->clear();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_ATTACK_AREA);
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

/// command 0x19: +284, 755E20, state 38
void RA3AIUpdateInterface::privateExit( Object *objectToExit, CommandSourceType cmdSource )
{
	if (objectToExit == nullptr)
		objectToExit = getObject()->getContainedBy();
	if (objectToExit == nullptr)
		return;
	if (objectToExit->isDisabledByType(DISABLED_SUBDUED) && subduedHoldsPassengers())
		return;
	// (753BB0) what it gets out of is seen as it is: the Sudden Transport's disguise. GGC_RA3_ORD_EXITDISG_OLD=1: it keeps it
	if (asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_EXITDISG_OLD")))
		if (RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of(objectToExit))
			if (disguise->isDisguised())
				disguise->ra3Undisguise();
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(objectToExit);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_EXIT);
}

/// command 0x39: +296, 755F10, state 51
void RA3AIUpdateInterface::privateExitInstantly( Object *objectToExit, CommandSourceType cmdSource )
{
	if (objectToExit == nullptr)
		objectToExit = getObject()->getContainedBy();
	if (objectToExit == nullptr)
		return;
	if (objectToExit->isDisabledByType(DISABLED_SUBDUED) && subduedHoldsPassengers())
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(objectToExit);
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_EXIT_INSTANTLY);
}

/// command 0x1A: +312, 721F70: its contain's +144 (they are seen) and +136 (all out)
void RA3AIUpdateInterface::privateEvacuate( Int exposeStealthUnits, CommandSourceType cmdSource )
{
	if (getObject()->isDisabledByType(DISABLED_SUBDUED) && subduedHoldsPassengers())
		return;
	// (54B0A0: command 5 with the same source) it stops first, whoever says so and whatever it does. Not inside its own update: the
	// original's state 28 gives 0x1A while the root runs, so it is kept till 28 is over, and 108 (7EEB10) does not come here at
	// all. Not an aircraft yet: our landing before it lets them out is no state of the original's.
	// GGC_RA3_ORD_EVACIDLE_OLD=1: the player's order stops an attack, nothing else
	const Bool stops = !m_isInUpdate && getRA3JetAIUpdate() == nullptr && asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_EVACIDLE_OLD"));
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
/// command 0x1D: +324, 722160, state 16
void RA3AIUpdateInterface::privateGuardPosition( const Coord3D *pos, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile() || getObject()->isKindOf(KINDOF_PROJECTILE))
		return;
	m_guardTargetType[m_guardTargetType[1] == GUARDTARGET_NONE ? 1 : 0] = GUARDTARGET_LOCATION;
	Coord3D at = *pos;
	if (cmdSource == CMD_FROM_PLAYER)
	{
		Region3D r;
		TheTerrainLogic->getExtent(&r);
		if (!r.containsWithin(at.asCoord2D()))
			at = TheTerrainLogic->findClosestEdgePoint(&at);
	}
	m_locationToGuard = at;
	m_guardMode = guardMode;
	getStateMachine()->clear();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_GUARD);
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

/// command 0x33: +320, 722280, state 24
void RA3AIUpdateInterface::privateGuardTunnelNetwork( GuardMode guardMode, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile() || getObject()->isKindOf(KINDOF_PROJECTILE))
		return;
	m_guardMode = guardMode;
	getStateMachine()->clear();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_GUARD_TUNNEL_NETWORK);
}

//-------------------------------------------------------------------------------------------------
/// command 0x25: +348, 7219D0, state 37: the angle to where it is now (it is not followed)
/// GGC_RA3_ORD_FACE_OLD=1: state 36, followed; and 0x26's place moved into the map
void RA3AIUpdateInterface::privateFaceObject( Object *target, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile())
		return;
	if (asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_FACE_OLD")))
	{
		if (target != nullptr)
			privateFacePosition(target->getPosition(), cmdSource);
		return;
	}
	getStateMachine()->clear();
	getStateMachine()->setGoalObject(target);
	clearBlocked();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_FACE_OBJECT);
}

/// command 0x26: +352, 721A50, state 37
void RA3AIUpdateInterface::privateFacePosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (!getObject()->isMobile())
		return;
	getStateMachine()->clear();
	if (asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_FACE_OLD")))
		getStateMachine()->setGoalPosition(pos);
	else
	{
		setGoalPositionClipped(pos, cmdSource);
		clearBlocked();
	}
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_FACE_POSITION);
}

/// command 0x27: +372, 721FE0, state 17
void RA3AIUpdateInterface::privateWander( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile())
		enterWaypointState(way, cmdSource, AI_WANDER);
}

/// command 0x28: +376, 722020, state 41
void RA3AIUpdateInterface::privateWanderInPlace( CommandSourceType cmdSource )
{
	if (!getObject()->isMobile())
		return;
	getStateMachine()->clear();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_WANDER_IN_PLACE);
}

/// command 0x29: +384, 7220A0, state 18
void RA3AIUpdateInterface::privatePanic( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile())
		enterWaypointState(way, cmdSource, AI_PANIC);
}

/// command 0x2D without frames: +392, 6F0310, state 42 (with frames a temporary one: ra3BusyFor)
void RA3AIUpdateInterface::privateBusy( CommandSourceType cmdSource )
{
	getStateMachine()->clear();
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_BUSY);
}

//-------------------------------------------------------------------------------------------------
/// (+492, 7A9A90) just put in a team: it does what one of the others does; alone, it goes on with what it does
/// GGC_RA3_ORD_JOIN_OLD=1: alone, it stops
void RA3AIUpdateInterface::joinTeam()
{
	if (isAiInDeadState() || !getObject()->isMobile())
		return;
	Object *other = nullptr;
	for (DLINK_ITERATOR<Object> it = getObject()->getTeam()->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		Object *member = it.cur();
		if (member != nullptr && member != getObject() && member->getAI() != nullptr && !member->isDisabledByType(DISABLED_HELD))
		{
			other = member;
			break;
		}
	}
	if (other == nullptr && asOriginal(GGC_LOGIC_ENV("GGC_RA3_ORD_JOIN_OLD")))
		return;
	chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint(nullptr);
	if (other == nullptr)
		return;
	AIUpdateInterface *ai = other->getAI();
	if (ai->isIdle())
	{
		aiMoveToPosition(other->getPosition(), CMD_FROM_AI);
		return;
	}
	if (ai->getGoalObject() != nullptr)
		getStateMachine()->setGoalObject(ai->getGoalObject());
	else
		getStateMachine()->setGoalPosition(ai->getGoalPosition());
	// (its own state's number, cleared above: none, so the machine's first; the original's the same)
	const StateID state = getCurrentStateID();
	setLastCommandSource(CMD_FROM_AI);
	getStateMachine()->setState(state);
}

/// (+544, 6D9630) out of what it is in, by this path: 7 for 10 seconds, whatever locks the machine
void RA3AIUpdateInterface::doQuickExit( std::vector<Coord3D> *path )
{
	const Bool locked = getStateMachine()->isLocked();
	getStateMachine()->unlock();
	getStateMachine()->setGoalPath(path);
	getStateMachine()->setTemporaryState(AI_FOLLOW_EXITPRODUCTION_PATH, 10 * LOGICFRAMES_PER_SECOND);
	if (locked)
		getStateMachine()->lock("Relocking in doQuickExit.");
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
