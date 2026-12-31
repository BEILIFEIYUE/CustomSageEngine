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

// FILE: RA3AIUpdateOrders.cpp
// Desc: Red Alert 3's versions of AIUpdateInterface's orders, path requests and target choice (ZH's are in AIUpdate.cpp)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/PerfStats.h"
#include "Common/LogicSwitch.h"
#include "Common/ActionManager.h"
#include "Common/GameState.h"
#include "Common/CRCDebug.h"
#include "Common/GlobalData.h"
#include "Common/CustomSageRules.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/PerfTimer.h"
#include "Common/UnitTimings.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"  // useful for printing quick debug strings when we need to
#include "GameLogic/AI.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3TargetScan.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/RA3Orders.h"
#include "Common/RA3Game.h"	// (S-B) the Duplicate distances
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"	// (S-A2) ra3GiveKeptCommand
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "Common/SpecialPower.h"	// (S-A2)
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/SageFsm.h"
#include <typeinfo>
#include "GameLogic/AI/Steering/SteeringBaseline.h" // P1-S1 baseline instrumentation
#include "GameLogic/AI/Steering/SteeringSystem.h" // CustomSageEngine nav redesign P1
#include "GameLogic/AI/NavMesh/NavMeshSystem.h" // CustomSageEngine nav redesign P2-3
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Mover.h"	// CustomSageEngine (rules 4, M2)
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"	// CustomSageEngine (bridges, commit 3)
#include "GameLogic/RA3PushGame.h"	// CustomSageEngine (rules 4, M3)
#include "GameLogic/Module/AIUpdate.h"
#include "Common/UnitTrace.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3OCLMonitorUpdate.h"
#include "GameLogic/Module/RA3HitReactionBehavior.h"
#include "GameLogic/Module/RA3EmotionTrackerUpdate.h"
#include "GameLogic/Module/RA3AttackAssistResponseBehavior.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/ProneUpdate.h"
#include "GameLogic/Module/DeliverPayloadAIUpdate.h"
#include "GameLogic/Module/HackInternetAIUpdate.h"
#include "GameLogic/Module/HordeUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/TurretAI.h"
#include "GameLogic/Weapon.h"
#include "GameNetwork/GameInfo.h"	// (merge 12-14) TheGameInfo
#include "Common/Radar.h"									// For TheRadar
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include <map>
#include <cstring>	// (S-C1) strcmp

/// the original's way for Red Alert 3's own games, unless its switch is at 1 (Command & Conquer 3's: not read there, as before)
static Bool asRA3( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}



/// CustomSageEngine (rules 4, M3 commit D2) CSE_RA3_GOALCLAIM_EARLY_OLD=1: the goal claimed when the pathfinder's queue reaches
/// the unit (doPathfind), as before; else as the path is asked for (requestPath)
static Bool ra3GoalClaimEarlyOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_EARLY_OLD") && CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_EARLY_OLD")[0] == '1';
	return old;
}


//-------------------------------------------------------------------------------------------------

/* Called by the pathfinder when it processes the pathfind queue.  Basically, it's our turn
to call use the PathfindServicesInterface to do a pathfind operation.  This shouldn't be called
(and in fact is very hard to do because PathfindServicesInterace is private to the pathfinder)
except by the pathfinder during pathfind queue processing.  jba */
//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::doPathfind( PathfindServicesInterface *pathfinder )
{
	if (!m_waitingForPath) {
		// (70D310, E1) an answer nobody waits for any more is thrown away, but the one let go of is no more looked past after it
		if (ra3RequestStepsOn())
		{
			ra3SearchDropped( pathfinder );
			ra3IgnoreToo( INVALID_ID );
		}
		return;
	}
	//CRCDEBUG_LOG(("RA3AIUpdateInterface::doPathfind() for object %d", getObject()->getID()));
	m_waitingForPath = FALSE;
	// (P2 LINE_NOW) a request asked for while this one is served is queued (requestPath serves at once only outside doPathfind)
	RA3AIUpdateInterface *const ra3 = this;
	struct RA3InDoPathfind { RA3InDoPathfind() { ++RA3AIUpdateInterface::s_ra3InDoPathfind; } ~RA3InDoPathfind() { --RA3AIUpdateInterface::s_ra3InDoPathfind; } } ra3InDoPathfind;
	// (70D310, E1) whatever this gives, a path or none, the one let go of (ra3IgnoreToo) is no more looked past after it; but for a path in
	// hand that leads there already (7866A0: nothing is delivered)
	struct RA3Delivered
	{
		RA3AIUpdateInterface *m_ai;
		RA3Delivered( RA3AIUpdateInterface *ai ) : m_ai( ai ) { RA3AIUpdateInterface::s_ra3SamePathKept = FALSE; }
		~RA3Delivered() { if (!RA3AIUpdateInterface::s_ra3SamePathKept) m_ai->ra3IgnoreToo( INVALID_ID ); RA3AIUpdateInterface::s_ra3SamePathKept = FALSE; }
	} ra3Delivered( this );
	const Bool ra3Extend = ra3 != nullptr && ra3->m_ra3Extending;
	if (ra3 != nullptr)
	{
		ra3->m_ra3Extending = FALSE;
		ra3->m_ra3ExtendCount = ra3Extend ? ra3->m_ra3ExtendCount + 1 : 0;
		RA3Pathfinder::get()->ra3SetExtendCount( ra3->m_ra3ExtendCount );
	}
	else if (RA3Pathfinder::get() != nullptr)
		RA3Pathfinder::get()->ra3SetExtendCount( 0 );
	UnitTrace::PathScope unitTraceScope(this, getObject());	// CustomSageEngine (T1): the unit trace, the path it got
	if (m_isSafePath && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_SAFE_DELIVER_OLD") ))
	{
		ra3ComputeSafePath( pathfinder );
		return;
	}
	if (m_isSafePath) {
		destroyPath();
		Coord3D pos1, pos2;
		pos1.set(-1000,-1000,0);
		Object *repulsor = TheGameLogic->findObjectByID(m_repulsor1);
		if (repulsor) {
			pos1 = *repulsor->getPosition();
		}
		pos2 = pos1;
		repulsor = TheGameLogic->findObjectByID(m_repulsor2);
		if (repulsor) {
			pos2 = *repulsor->getPosition();
		}
		m_path = pathfinder->findSafePath(getObject(), getPathfindLocoProps(),
			getObject()->getPosition(),
			&pos1, 	&pos2,
			getObject()->getVisionRange() + TheAI->getAiData()->m_repulsedDistance);
		return;
	}
	if (m_isApproachPath & !isDoingGroundMovement()) {
		m_isApproachPath = false;
	}
	if (m_isApproachPath && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_APPROACH_GRID_OLD") ) && RA3Pathfinder::ra3E1R4(getObject())
		&& RA3Pathfinder::get()->ra3Grid20On(getObject(), getLocomotorSetValidSurfaces(), TRUE)
		&& !RA3Pathfinder::get()->ra3G20FallbackOn(getObject(), &m_requestedDestination))
	{
		ra3ComputeApproachPath( pathfinder );
		return;
	}
	if (m_isApproachPath) {
		destroyPath();
		// CustomSageEngine (new pathfinding, Red Alert 3 survey 2026-11-01): a unit the navmesh serves gets its approach path (as
		// near as it can go) from the navmesh, as its other paths; none there: the grid's closest path, as before (it
		// searched up to 20000 cells for ships sent at targets inland). CSE_NAVMESH_APPROACH_OLD=1: the grid
		const Bool s_approachOld = CSE_LOGIC_ENV("CSE_NAVMESH_APPROACH_OLD") && CSE_LOGIC_ENV("CSE_NAVMESH_APPROACH_OLD")[0] == '1';
		if (!s_approachOld && CustomSageRules::pathPart(CustomSageRules::PATH_NAVQUERY) && TheNavMesh != nullptr
			&& NavMeshSystem::kindOf(getObject()) >= 0 && NavMeshSystem::layerServed(getObject()->getLayer())
			&& NavMeshSystem::layerServed(TheTerrainLogic->getLayerForDestination(&m_requestedDestination)) && !m_isBlockedAndStuck)
		{
			Bool toNearest = FALSE;
			m_path = TheNavMesh->findPath(getObject(), getObject()->getPosition(), &m_requestedDestination, &toNearest);
			if (m_path != nullptr)
				m_path->markOptimized();
		}
		// CustomSageEngine (P-B PF-09; CSE_RA3_GENERALS_ZONES_OLD) without Generals' zones a unit the 20-unit search serves takes it first
		// (its goal backed off by 6B1820, its partial path: as near as it gets); none: the closest path on our cells of 10. Command & Conquer 3's and
		// CSE_RA3_APPROACH_GRID_OLD=1's alone: Red Alert 3's went to ra3ComputeApproachPath above, one search and no other after it (7A9510's case 3,
		// 6B3250, 70D310, E1). Nor is it a miner's: only the states 8180F0 and 8236F0 ask for this kind (7A9650); a miner's way is asked as any move's
		// (7A9580), and none found is none (computePath: CSE_RA3_CLOSEST_FALLBACK_OLD)
		if (m_path == nullptr && RA3Pathfinder::ra3NoGeneralsZones()
			&& RA3Pathfinder::get()->ra3Grid20On(getObject(), getLocomotorSetValidSurfaces(), TRUE))
		{
			RA3Pathfinder::get()->ra3SetWantPartial( TRUE );
			m_path = pathfinder->findPath(getObject(), getPathfindLocoProps(), getObject()->getPosition(), &m_requestedDestination);
			RA3Pathfinder::get()->ra3SetWantPartial( FALSE );
			(void)RA3Pathfinder::get()->ra3TakePartial();
		}
		if (m_path == nullptr)
			m_path = pathfinder->findClosestPath(getObject(), getPathfindLocoProps(), getObject()->getPosition(),
				&m_requestedDestination, m_isBlockedAndStuck, 0.2f, FALSE );
		if (isDoingGroundMovement() && getPath()) {
			RA3Pathfinder::get()->updateGoalOfOrder(getObject(), getPath()->getLastNode()->getPosition(),	// (70D310: the order's number stays)
				getPath()->getLastNode()->getLayer());
		}
		return;
	}
	if (ra3Extend && (m_ra3PathOfAttack || m_ra3PathOfSafe))
	{
		ra3ExtendAttackPath( pathfinder );
		return;
	}
	if (m_isAttackPath) {
		Object *victim = nullptr;
		if (m_requestedVictimID != INVALID_ID) {
			victim = TheGameLogic->findObjectByID(m_requestedVictimID);
		}
		if (computeAttackPath(pathfinder, victim, &m_requestedDestination))	{
			// CustomSageEngine (P0-5 path cap, rules 4): a partial attack path (6B24E0) places no goal claim (70D310: 6988B0)
			if (getPath() && !(RA3Pathfinder::get() != nullptr && RA3Pathfinder::get()->ra3TakePartial())
				&& !(m_ra3PathPartial && (m_ra3PathOfAttack || ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_CONTACT_APPEND_OLD") )))) {
				RA3Pathfinder::get()->updateGoalOfOrder(getObject(), getPath()->getLastNode()->getPosition(),
					getPath()->getLastNode()->getLayer());
			}
			//CRCDEBUG_LOG(("RA3AIUpdateInterface::doPathfind() - m_isAttackPath = TRUE after computeAttackPath"));
			m_isAttackPath = TRUE;
			return;
		}
		//CRCDEBUG_LOG(("RA3AIUpdateInterface::doPathfind() - m_isAttackPath = FALSE after computeAttackPath()"));
		m_isAttackPath = FALSE;
		// (7A9510's case 2 -> 796500 -> 786C80, E1) an attack's path is the attack's search or none: no move to the target after it
		if (ra3AttackSearchAlone())
			return;
		if (victim) {
			m_requestedDestination = *victim->getPosition();
			/* find a pathable destination near the victim.*/
			TheAI->pathfinder()->adjustToPossibleDestination(getObject(), getPathfindLocoProps(), &m_requestedDestination);
			ignoreObstacle(victim);
		}
	}
	// CustomSageEngine (rules 4, M3; CSE_RA3_GOALCLAIM_EARLY_OLD=1 alone: 1.12 picks and claims as the move begins, 820DB0 -> 6114D0 and 801F90, E1) a stand-in, E3
	// (test11: of two vehicles sent to one point the later stops ~36 short): the final goal moved to the
	// nearest spot no other unit claims (Pathfinder::adjustDestination: no other unit's goal, nor a standing unit, on its
	// cells), then claimed (updateGoal below); the claim goes with the unit's next goal. Red Alert 3's pushing does not
	// keep units apart (they may overlap), so 25 sent to one point stood on one spot. CSE_RA3_GOALCLAIM_OFF=1: the goal as given.
	// (M3 commit D2: round 20 A 20.3.1 confirms it in direction, E1 for the order, the search body not seen; it is made as
	// the path is asked for, requestPath: here only with CSE_RA3_GOALCLAIM_EARLY_OLD=1)
	const Bool s_goalClaimOff = CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_OFF") && CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_OFF")[0] == '1';
	if (!s_goalClaimOff && ra3GoalClaimEarlyOld() && m_isFinalGoal && !m_isBlockedAndStuck && isDoingGroundMovement() && RA3Push::active(getObject()))
	{
		const Coord3D asked = m_requestedDestination;
		if (RA3Push::goalAdjust23(getObject()))	// (round 23 23.2.4: 6114D0's 6ACF10, RA3Pathfinder::adjustGoalRA3v23)
		{
			if (!RA3Push::goalAdjust23Nearest() || !RA3Pathfinder::get()->adjustGoalNearestRA3(getObject(), getPathfindLocoProps(), &m_requestedDestination, TRUE))	// (c50: 6114D0's, pick)
				RA3Pathfinder::get()->adjustGoalRA3v23(getObject(), &m_requestedDestination);
		}
		else if (RA3Push::goalAdjust3x3(getObject()))	// (M3 commit D2, round 21 B D-4: 6ACF10's 3 x 3)
			RA3Pathfinder::get()->adjustGoalRA3(getObject(), &m_requestedDestination);
		else if (!TheAI->pathfinder()->adjustDestination(getObject(), getPathfindLocoProps(), &m_requestedDestination))
			m_requestedDestination = asked;
		TheAI->pathfinder()->updateGoal(getObject(), &m_requestedDestination, TheTerrainLogic->getLayerForDestination(&m_requestedDestination));
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[claim] f%u %u %s: goal %.1f %.1f -> %.1f %.1f\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
				getObject()->getTemplate()->getName().str(), asked.x, asked.y, m_requestedDestination.x, m_requestedDestination.y);
	}
	if (ra3 != nullptr) ra3->m_ra3Extending = ra3Extend;
	computePath(pathfinder, &m_requestedDestination);
	if (ra3 != nullptr) ra3->m_ra3Extending = FALSE;
	// (70D310 -> 6988B0, 6B3100, E1) the end of any path that gets there, a way to a place to attack from too.
	// CSE_RA3_ATTACK_CLAIM_OLD=1: of one to its last goal alone, as before
	// (7866A0's head, E1) nor of the one in hand that leads there already: nothing is handed over
	if ((m_isFinalGoal || RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ATTACK_CLAIM_OLD") )) && isDoingGroundMovement() && getPath() && !(ra3 != nullptr && ra3->m_ra3PathPartial) && !RA3AIUpdateInterface::s_ra3EmptyKept
		&& !(s_ra3SamePathKept && ra3RequestStepsOn())) {
		RA3Pathfinder::get()->updateGoalOfOrder(getObject(), getPath()->getLastNode()->getPosition(),
			getPath()->getLastNode()->getLayer());
	}
	// (70D310, E1: AI+0x430 0 with the answer; AI+0x1D8, the two seconds of 7A96B0, is another matter) it waits for nothing now
	if (m_queueForPathFrame > TheGameLogic->getFrame() && !ra3RequestStepsOn()) {
		m_waitingForPath = TRUE;
	}
#ifdef SLEEPY_AI
	// if we're no longer waiting for a path, make sure we wake up right away!
	if (!m_waitingForPath)
	{
		wakeUpNow();
	}
#endif
}


//-------------------------------------------------------------------------------------------------
/* Queues a pathfind request.  If we are able to compute a quick path without using the
pathfinder (air units just move point to point) it generates the path immediately.  Otherwise the path
will be processed when we get to the front of the pathfind queue. jba */
//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (test9): how long a path asked for within 3 frames of the last one waits. Generals: a second (against
/// spinning). Red Alert 3's units (RA3StateMachine) only until those 3 frames have passed: in test9.1 the original's
/// Guardian on GUARD turned back for its guard point as soon as it was 200 out (its VisionRange), ours drove on for
/// 15 more frames (75 further) because the way back came right after the chase's last path. CSE_RA3_REPATH_WAIT_OLD=1:
/// a second, as before
static Int ra3QuickRepathWait(const Object *obj, UnsignedInt pathTimestamp)
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_REPATH_WAIT_OLD") && CSE_LOGIC_ENV("CSE_RA3_REPATH_WAIT_OLD")[0] == '1';
	if (old || !TheGlobalData->m_ra3Only || !RA3StateMachine::usedFor(obj))
		return LOGICFRAMES_PER_SECOND;
	const Int wait = (Int)(pathTimestamp + 3) - (Int)TheGameLogic->getFrame();
	return wait > 0 ? wait : 1;
}


Bool RA3AIUpdateInterface::ra3AsksWayBack() const
{
	RA3Pathfinder *const pathfinder = RA3Pathfinder::get();
	return RA3Pathfinder::ra3PatchSearchOn() && m_path != nullptr && ra3AskedHeldUp() && pathfinder->ra3MoverCellPassable( getObject(), m_requestedDestination,
		(Int)TheTerrainLogic->getLayerForDestination( &m_requestedDestination ), pathfinder->ra3SurfMask( getObject() ) );
}

void RA3AIUpdateInterface::requestPath( Coord3D *destination, Bool isFinalGoal, Bool ra3MayAdjust )
{
	// (6B0B10, E1) the request it has waiting, if any: see the end
	const struct { Coord3D to, from; Bool final, attack, approach, safe, fromRequest, heldUp, refused; ObjectID victim; } waiting = {
		m_requestedDestination, m_ra3RequestedFrom, m_isFinalGoal, m_isAttackPath, m_isApproachPath, m_isSafePath, m_ra3FromRequest, m_ra3RequestedHeldUp,
		m_ra3LineRefused, m_requestedVictimID };
	const Int waitingKind = m_ra3RequestedKind;
	const ObjectID waitingIgnored = m_ra3RequestedIgnored;
	const WeaponTemplate *const waitingWeapon = m_ra3RequestedWeapon;
	const Bool someWaiting = RA3Pathfinder::get() != nullptr && RA3Pathfinder::get()->ra3HasWaiting( getObject()->getID() );
	const Bool wayBackWaiting = someWaiting && !waiting.attack && !waiting.approach && !waiting.safe && ra3AsksWayBack();

	if (getLocomotorSetValidSurfaces() == 0) {
		if (ra3RequestStepsOn())
			return;		// (7A9580's first question, E1: AI+528) nothing is asked for
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}
	RA3AIUpdateInterface *const ra3 = this;
	PerfStats::count(PerfStats::CNT_REQ_MOVE);

	//DEBUG_LOG(("Request Frame %d, obj %s %x", TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(), getObject()));
	m_requestedDestination = *destination;
	m_isFinalGoal = isFinalGoal;
	CRCDEBUG_LOG(("RA3AIUpdateInterface::requestPath() - m_isAttackPath = FALSE for object %d", getObject()->getID()));
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	ra3NoteRequest( TRUE );	// (what is asked for is known only now)
	// CustomSageEngine (rules 4, M3 commit D2; IDA round 20 A 20.3.1 and item 6, E1: 83 StartMove's enter 820DB0 -> 6114D0 moves
	// the goal (6ACF10, not exported), 85 CreatePath's enter 801F90 -> 6DD230 -> Cell_keep8 claims it at once, the old
	// claim given back first (6982C0), before the path exists): the goal claim (doPathfind's stand-in) as the path is
	// asked for, unit by unit in the frame's order, so a later one sees the claims made before it in the same frame
	// (test11 S1', E3; DEVLOG: "the first plan of a group moves no goal"). Claimed but not moved for a goal object or with
	// the status 93 IS_LEAVING_FACTORY (6FBFD0). CSE_RA3_GOALCLAIM_EARLY_OLD=1: as before (doPathfind)
	// No more: (7A9580, 7A9510, 786940, E1) asking for a path moves no goal and claims none. The state that asks has done both as it began (83:
	// 820DB0 -> 6114D0, 85: 801F90, a move of its own: 817C90; ours pickAtStart, RA3CreatePathState, enter112), and does not again when it asks
	// once more on its way (7F0460). CSE_RA3_REQPATH_PICK_OLD=1: both here too, each time, as before
	const Bool s_goalClaimOffEarly = CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_OFF") && CSE_LOGIC_ENV("CSE_RA3_GOALCLAIM_OFF")[0] == '1';
	Bool ra3Claimed = FALSE;
	if (!ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_REQPATH_PICK_OLD") ) && !s_goalClaimOffEarly && !ra3GoalClaimEarlyOld() && m_isFinalGoal
		&& !m_isBlockedAndStuck && isDoingGroundMovement() && RA3Push::active(getObject()))
	{
		static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
		// (SG2, MAYADJUST) the move machine's +124 0 (ra3MayAdjust FALSE: 85's): claimed, not moved (6FBFD0 false: 6114D0
		// neither picks nor calls 6ACF10); nor with 6FBFD0's status 8 PARACHUTING (R38A R38-01, E1)
		const Bool mayMove = ra3MayAdjust && getStateMachine()->getGoalObject() == nullptr
			&& !(leaving >= 0 && RA3WeaponStatuses::isOn(getObject(), leaving))
			&& !(RA3Pathfinder::ra3Rules4Game() && !RA3Pathfinder::ra3MayAdjustOld() && getObject()->testStatus(OBJECT_STATUS_PARACHUTING));
		const Coord3D asked = m_requestedDestination;
		if (mayMove && RA3Push::goalAdjust23(getObject()))	// (round 23 23.2.4: 6114D0's 6ACF10, RA3Pathfinder::adjustGoalRA3v23)
		{
			if (!RA3Push::goalAdjust23Nearest() || !RA3Pathfinder::get()->adjustGoalNearestRA3(getObject(), getPathfindLocoProps(), &m_requestedDestination, TRUE))	// (c50: 6114D0's, pick)
				RA3Pathfinder::get()->adjustGoalRA3v23(getObject(), &m_requestedDestination);
		}
		else if (mayMove && RA3Push::goalAdjust3x3(getObject()))	// (round 21 B D-4: 6ACF10's 3 x 3)
			RA3Pathfinder::get()->adjustGoalRA3(getObject(), &m_requestedDestination);
		else if (mayMove && !TheAI->pathfinder()->adjustDestination(getObject(), getPathfindLocoProps(), &m_requestedDestination))
			m_requestedDestination = asked;
		RA3Pathfinder::get()->updateGoalOfOrder(getObject(), &m_requestedDestination, TheTerrainLogic->getLayerForDestination(&m_requestedDestination));
		ra3Claimed = TRUE;
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[claim] f%u %u %s: goal %.1f %.1f -> %.1f %.1f (as asked for%s)\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), asked.x, asked.y,
				m_requestedDestination.x, m_requestedDestination.y, mayMove ? "" : "; a goal object or leaving its factory: not moved");
	}
	// (7A9510's end, E1) answered in the call: awake in the next frame, unless this is its own update. CSE_RA3_PATHWAKE_OLD=1: not, as before
	const Bool ra3PathWakes = ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_PATHWAKE_OLD") );
	// (786940 begins with one more question: whether the next node of the path in hand has a waypoint's number, +0x20. None has: RA3Path.h)
	if (canComputeQuickPath()) {
		computeQuickPath(ra3Claimed ? &m_requestedDestination : destination);
		if (ra3PathWakes)
			wakeUpNow();
		return;
	}
	m_waitingForPath = TRUE;
	// (CustomSageEngine, IDA round 15, 15.6.2: CSE_RA3_GUARD_RETURN_LOG=1: each way back that is no longer held back)
	static const Bool atOnceLog = getenv("CSE_RA3_GUARD_RETURN_LOG") && getenv("CSE_RA3_GUARD_RETURN_LOG")[0] == '1';
	if (atOnceLog && ra3 != nullptr && ra3->m_ra3PathAtOnce && m_pathTimestamp > TheGameLogic->getFrame()-3)
		fprintf(stderr, "[ra3guardreturn] f%u %s %u: back at once (the last path %d frames ago)\n", TheGameLogic->getFrame(),
			getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), (Int)(TheGameLogic->getFrame() - m_pathTimestamp));
	// (7A9580 -> 7A9510 -> 786940, E1) asked for at once, however short a time after the last one: only the way away from another
	// (7A96B0: requestSafePath) waits. CSE_RA3_REQPATH_WAIT_OLD=1: till 3 frames after the last, as before
	const Bool ra3NoWait = ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_REQPATH_WAIT_OLD") );
	if (!ra3NoWait && m_pathTimestamp > TheGameLogic->getFrame()-3 && !(ra3 != nullptr && ra3->m_ra3PathAtOnce)) {
		/* Requesting path very quickly.  Can cause a spin. */
		//DEBUG_LOG(("%d Pathfind - repathing in less than 3 frames.  Waiting 1 second",
			//TheGameLogic->getFrame()));
		setQueueForPathTime(ra3QuickRepathWait(getObject(), m_pathTimestamp));
		// See if it has been too soon.
		// jba intense debug
		//DEBUG_LOG(("Info - RePathing very quickly %d, %d.", m_pathTimestamp, TheGameLogic->getFrame()));
		if (m_path && m_isBlockedAndStuck) {
			SteeringBaseline::g_unblockRepaths++; // P1-S1 baseline instrumentation
			setIgnoreCollisionTime(2*LOGICFRAMES_PER_SECOND);
			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
		}
		return;
	}
	UnitTrace::pathRequest(getObject(), "move", destination);	// CustomSageEngine (T1)
	// CustomSageEngine (rules 4, P2 LINE_NOW: ra3LineCase's note) its line goes through: its path now (doPathfind as the queue would
	// serve it: computePath's straight path, its curve, the goal on it, the scan; 786940 -> 7866A0 -> 70D310), not queued
	if (ra3 != nullptr && ra3->ra3LineNow())
	{
		if (RA3Push::logs(getObject()))
			fprintf(stderr, "[linenow] f%u %u %s: to %.1f %.1f: its line goes through, served at once\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), m_requestedDestination.x, m_requestedDestination.y);
		RA3AIUpdateInterface::s_ra3LineNowFor = getObject()->getID();
		const Bool served = RA3Pathfinder::get()->ra3ServeNow(getObject()->getID());
		RA3AIUpdateInterface::s_ra3LineNowFor = INVALID_ID;
		if (served)
		{
			if (ra3PathWakes)
				wakeUpNow();
			return;
		}
	}
	else if (s_ra3InDoPathfind == 0 && ra3LineNowOn() && RA3Pathfinder::ra3E1R4( getObject() ) && !m_ra3Extending && !ra3GoalClaimEarlyOld())
		// (786940, E1) asked once, here: the search that follows does not ask again whether the way is free by now. CSE_RA3_LINE_TWICE_OLD=1: it does
		m_ra3LineRefused = ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_LINE_TWICE_OLD") );
	// (6B0B10, E1) a request takes the place of the one that waits and goes to the end; one for the way back (type 5) does not: the one that waits stays as it
	// is, where it is. CSE_RA3_PATCH_KEEPS_PLACE_OLD=1: it does too, as before
	if (someWaiting && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_PATCH_KEEPS_PLACE_OLD") ) && ra3AsksWayBack())
	{
		if (!wayBackWaiting)
		{
			m_requestedDestination = waiting.to;
			m_ra3RequestedFrom = waiting.from;
			m_isFinalGoal = waiting.final;
			m_isAttackPath = waiting.attack;
			m_isApproachPath = waiting.approach;
			m_isSafePath = waiting.safe;
			m_ra3FromRequest = waiting.fromRequest;
			m_ra3RequestedHeldUp = waiting.heldUp;
			m_ra3LineRefused = waiting.refused;
			m_requestedVictimID = waiting.victim;
			m_ra3RequestedKind = waitingKind;
			m_ra3RequestedIgnored = waitingIgnored;
			m_ra3RequestedWeapon = waitingWeapon;
		}
		return;
	}
	TheAI->pathfinder()->queueForPath(getObject()->getID());

}

namespace RA3AI
{
Bool weaponInRange( const Object *obj, const Weapon *weapon, const Object *target, const Coord3D &at );	// (RA3FsmTable.cpp)
}

namespace RA3FireRound { Bool placeSeen( const Object *obj, const Weapon *weapon, const Coord3D *pos ); }	// 7F7A40: RA3FsmTable.cpp

/** (786C80, E1: 747220 for an object, 728540 for a point, both 725950) "in range: no path" by the test that sent it here (81C350's), so that one
	out of range by that test does get its path. CSE_RA3_ATTACKPATH_REACH_OLD=1: Zero Hour's test, as before: the two did not agree for a
	weapon that measures from the centres, or whose reach goes with the height, and the attack ended there */
static Bool attackPathInRange( const Object *source, const Weapon *weapon, const Object *victim, const Coord3D *victimPos )
{
	if (RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ATTACKPATH_REACH_OLD") ))
		return RA3AI::weaponInRange( source, weapon, victim, victim != nullptr ? *victim->getPosition() : *victimPos );
	return victim != nullptr ? weapon->isWithinAttackRange( source, victim ) : weapon->isWithinAttackRange( source, victimPos );
}

//-------------------------------------------------------------------------------------------------
/// (786C80 -> 7F7A40, E1) a place in reach needs no path only when it is in view from there, for one in the air as well, and always for a weapon that
/// looks at nothing (a MeleeWeapon, a ContactWeapon). CSE_RA3_ATTACK_PLACE_VIEW_OLD=1: the cells' view, of one on the ground alone, as before
static Bool placeViewOn()
{
	return RA3AIUpdateInterface::ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ATTACK_PLACE_VIEW_OLD") );
}

Bool RA3AIUpdateInterface::ra3ExtendsAttacks()
{
	return ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ATTACK_EXTEND_OLD") ) && RA3Pathfinder::ra3AttackSearchOn() && RA3Pathfinder::ra3PathCapOn();
}

/// (6B24E0: the request's +180, +182; 6988B0) the path in hand is the ATTACK search's: whether it ends short, and what to go on toward
void RA3AIUpdateInterface::ra3NoteAttackPath( const Coord3D &goal )
{
	RA3Pathfinder *pf = RA3Pathfinder::get();
	const Bool partial = pf->ra3TakePartial(), cut = pf->ra3TakeHierCut( getObject()->getID() );
	m_ra3PathPartial = partial;
	m_ra3PathFromSearch = partial || cut;
	m_ra3ExtendNow = cut;
	m_ra3ExtendGoal = goal;
	m_ra3PathOfAttack = TRUE;
	// (70D950, E1: CSE_RA3_RING_ANY_PATH_OLD) it waits in ring 1 already: this path's turn is that one's
	if (RA3Pathfinder::ra3ExtendRingOn() && pf->ra3InRing1( getObject()->getID() ) && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_RING_ANY_PATH_OLD") ))
		m_ra3ExtendNow = m_ra3PathFromSearch = TRUE;
	// (6ABD90 -> 6D9200) its route cut: at once
	if (cut && RA3Pathfinder::ra3Ring1On())
		pf->ra3PushRing1( getObject()->getID() );
}

void RA3AIUpdateInterface::ra3NoteSafePath( const Coord3D away[2], Real radius )
{
	RA3Pathfinder *pf = RA3Pathfinder::get();
	const ObjectID id = getObject()->getID();
	const Bool cut = pf->ra3TakeHierCut( id );
	m_ra3PathOfSafe = TRUE;
	m_ra3PathAway[0] = away[0];
	m_ra3PathAway[1] = away[1];
	m_ra3PathRadius = radius;
	m_ra3ExtendGoal = m_requestedDestination;
	// (70D950) as ra3NoteAttackPath has it. The path itself is never one that ends short (+180, +182 stay 0): a cut way alone brings it here
	m_ra3ExtendNow = m_ra3PathFromSearch = cut
		|| (RA3Pathfinder::ra3ExtendRingOn() && pf->ra3InRing1( id ) && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_RING_ANY_PATH_OLD") ));
	if (cut && RA3Pathfinder::ra3Ring1On())
		pf->ra3PushRing1( id );
}

//-------------------------------------------------------------------------------------------------
Coord3D RA3AIUpdateInterface::ra3AttackPlace( const Object *victim, const Coord3D &place ) const
{
	Coord3D to = victim != nullptr ? *victim->getPosition() : place;
	if (victim != nullptr && victim->isKindOf( KINDOF_BRIDGE ))
	{
		TBridgeAttackInfo info;
		TheTerrainLogic->getBridgeAttackPoints( victim, &info );
		const Real toFirst = ThePartitionManager->getDistanceSquared( getObject(), &info.attackPoint1, FROM_BOUNDINGSPHERE_3D );
		const Real toSecond = ThePartitionManager->getDistanceSquared( getObject(), &info.attackPoint2, FROM_BOUNDINGSPHERE_3D );
		to = toSecond < toFirst ? info.attackPoint2 : info.attackPoint1;
	}
	to.z = TheTerrainLogic->getLayerHeight( to.x, to.y, victim != nullptr ? victim->getLayer() : LAYER_GROUND );
	return to;
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::ra3SearchDropped( PathfindServicesInterface *pathServices )
{
	Object *obj = getObject();
	RA3Pathfinder *pf = RA3Pathfinder::get();
	if (!m_ra3FromRequest || !ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_DROPPED_SEARCH_OLD") ) || !RA3Pathfinder::ra3E1R4( obj )
		|| !pf->ra3Grid20On( obj, getLocomotorSetValidSurfaces(), TRUE ))
		return;
	// (786940, E1) held up with a path in hand it asked by 6B3360, which wants that path; held up with none, as any other.
	// CSE_RA3_DROPPED_HELDUP_OLD=1: neither searched for
	if (m_ra3RequestedKind == RA3_ASKS_WAY && m_ra3RequestedHeldUp && (m_ra3RequestedOnPath || !ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_DROPPED_HELDUP_OLD") )))
		return;
	const ObjectID wasMoving = pf->ra3LineMovingId();
	const Weapon *weapon = m_ra3RequestedKind == RA3_ASKS_ATTACK ? ra3AttackWeapon() : nullptr;
	const Object *victim = m_requestedVictimID != INVALID_ID ? TheGameLogic->findObjectByID( m_requestedVictimID ) : nullptr;
	RA3AsAsked asAsked( *this, FALSE );
	pf->ra3SetExtendCount( 0 );
	pf->setIgnoreObstacleID( getIgnoredObstacleID() );
	Path *found = nullptr;
	if (m_ra3RequestedKind == RA3_ASKS_AWAY)
		found = pathServices->findSafePath( obj, getPathfindLocoProps(), ra3PathFrom(), &m_ra3RequestedAway[0], &m_ra3RequestedAway[1], m_ra3RequestedRadius );
	else if (m_ra3RequestedKind == RA3_ASKS_ATTACK)
	{
		if (weapon != nullptr)
		{
			pf->ra3SetAskedWeapon( m_ra3RequestedWeapon );
			found = pathServices->findAttackPath( obj, getPathfindLocoProps(), ra3PathFrom(), victim, &m_ra3RequestedPlace, weapon );
			pf->ra3SetAskedWeapon( nullptr );
		}
	}
	else
	{
		const Bool asNear = m_ra3RequestedKind == RA3_ASKS_APPROACH && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_APPROACH_COST_OLD") );
		pf->ra3SetLineMoving( ra3AskedHeldUp() ? obj->getID() : INVALID_ID );
		pf->ra3SetAllyCostMode( TRUE );
		pf->ra3SetWantPartial( TRUE );
		pf->ra3SetBestFactor( asNear ? 0.05f : 0.0f );
		found = pathServices->findPath( obj, m_ra3LocomotorSet, ra3PathFrom(), &m_requestedDestination );
		pf->ra3SetBestFactor( 0.0f );
		pf->ra3SetWantPartial( FALSE );
		pf->ra3SetAllyCostMode( FALSE );
		pf->ra3SetLineMoving( wasMoving );
	}
	pf->setIgnoreObstacleID( INVALID_ID );
	if (found != nullptr)
		deleteInstance( found );
	pf->ra3TakePartial();
	pf->ra3TakeHierCut( obj->getID() );
	pf->ra3TakeG20NoProgress();
	pf->ra3TakeG20NoBest();
	m_ra3FromRequest = FALSE;
	if (RA3Push::logs( obj ))
		fprintf( stderr, "[pf] f%u %u %s: nobody waits for its path (kind %d) any more: searched for, thrown away\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), m_ra3RequestedKind );
}

/** (786C80, E1) an attack's path is only looked for (6B3580, in the queue) for one that cannot fly, or is not in the air now, and is out of range or does
	not see its target; the others have it at once, or need none. A contact weapon's is an ordinary path to the target: left to the queue whatever
	it takes. CSE_RA3_ATTACK_NOW_OLD=1: always in the queue, behind the others' searches, as before */
Bool RA3AIUpdateInterface::ra3AttackAnsweredNow() const
{
	const Object *obj = getObject();
	const Weapon *weapon = ra3AttackWeapon();
	if (!ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ATTACK_NOW_OLD") ) || weapon == nullptr || weapon->isContactWeapon())
		return FALSE;
	if ((getLocomotorSetValidSurfaces() & LOCOMOTORSURFACE_AIR) != 0 && obj->isAboveTerrain())
		return TRUE;
	const Object *victim = m_requestedVictimID != INVALID_ID ? TheGameLogic->findObjectByID( m_requestedVictimID ) : nullptr;
	if (!attackPathInRange( obj, weapon, victim, &m_requestedDestination ))
		return FALSE;
	if (victim == nullptr && placeViewOn())
		return RA3FireRound::placeSeen( obj, weapon, &m_requestedDestination );
	return !isDoingGroundMovement() || (victim != nullptr && RA3ObjectExtension::isAirborne( victim ))
		|| !TheAI->pathfinder()->isAttackViewBlockedByObstacle( obj, *obj->getPosition(), victim, victim != nullptr ? *victim->getPosition() : m_requestedDestination );
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::computeAttackPath( PathfindServicesInterface *pathServices, const Object *victim, const Coord3D* victimPos )
{
	RA3AIUpdateInterface *const ra3 = this;
	//CRCDEBUG_LOG(("RA3AIUpdateInterface::computeAttackPath() for object %d", getObject()->getID()));
	// See if it has been too soon.
	if (m_pathTimestamp >= TheGameLogic->getFrame()-2)
	{
		// jba intense debug
		//CRCDEBUG_LOG(("Info - RePathing very quickly %d, %d.", m_pathTimestamp, TheGameLogic->getFrame()));
		if (m_path && m_isBlockedAndStuck)
		{
			setIgnoreCollisionTime(2*LOGICFRAMES_PER_SECOND);
			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
			return TRUE;
		}
	}
	Bool landBound = FALSE;
	// Note - if a truck happens to pop into the air and gets a move to command, it still
	// needs to pathfind.  So only skip pathfinding for airborne things that can fly... jba.
	if (!(getLocomotorSetValidSurfaces() & LOCOMOTORSURFACE_AIR))
  {
		landBound = TRUE;
	}

	Object* source = getObject();
	if (!victim && !victimPos)
	{
		//CRCDEBUG_LOG(("RA3AIUpdateInterface::computeAttackPath() - victim is null"));
		return FALSE;
	}

	const Weapon *weapon = ra3AttackWeapon();
	// (786C80, 6B4160, E1) whether it needs a path was asked as the search was; when its turn comes it is searched for, in range by then or not.
	// CSE_RA3_ATTACK_ASKED_OLD=1: asked again then, as before
	const Bool asked = m_ra3AttackAsked && m_ra3FromRequest && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ATTACK_ASKED_OLD") );
	m_ra3AttackAsked = FALSE;
	if (!weapon)
	{
		DEBUG_CRASH(("no weapon in AIUpdateInterface::computeAttackPath"));
		return FALSE;
	}

	// is our weapon within attack range?
	// if so, just return TRUE with no path.
	// CustomSageEngine (rules 4, E253 12-14, BIRTH_RELOAD_ALL's: r27 C section 8 / 786C80, E1: a circling jet's path request skips "in range: no move"
	// (vt+592), its path the circle's below (S-E3 = SM-13 W-7)) a circling jet (ra3CirclePathOn) in the air asks no range here: a new plane
	// whose weapon still reloads over its target loops round again, as the original's 811FC0 1 -> 1 (before, this "in range" gave no path
	// and 85 failed: its attack ended). With CSE_RA3_BIRTH_RELOAD_ALL_OLD=1 (the HEAD's, the plane full and firing on its first pass): as
	// before
	const Bool ra3CircleNoRange = !landBound && RA3AIUpdateInterface::ra3CirclePathOn(source) && RA3Weapon::ra3BirthReloadAllOn() && source->isAboveTerrain();
	if (ra3CircleNoRange || asked)
	{
	}
	else if (victim != nullptr)
	{
		if (attackPathInRange(source, weapon, victim, nullptr))
		{
			Bool viewBlocked = FALSE;
			if (isDoingGroundMovement() && !RA3ObjectExtension::isAirborne( victim ))		// (786C80)
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), victim, *victim->getPosition());
			}
			if (!viewBlocked)
			{
				destroyPath();
				//CRCDEBUG_LOG(("RA3AIUpdateInterface::computeAttackPath() - target is in range and visible"));
				return TRUE;
			}

		}
	}
	else if (victimPos != nullptr)
	{
		if (attackPathInRange(source, weapon, nullptr, victimPos))
		{
			Bool viewBlocked = FALSE;
			if (placeViewOn())
				viewBlocked = !RA3FireRound::placeSeen( source, weapon, victimPos );
			else if (isDoingGroundMovement())
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), nullptr, *victimPos);
			}
			if (!viewBlocked) {
				destroyPath();
				//CRCDEBUG_LOG(("RA3AIUpdateInterface::computeAttackPath() target pos is in range and visible"));
				return TRUE;
			}
		}
	}

	// Contact weapon
	if (weapon->isContactWeapon())
	{
		// Weapon is basically a contact weapon, like a car bomb.  The approach target logic
		// has been modified to let it approach the object, so just approach the target position.	jba.
		Coord3D tmp = *victimPos;
		destroyPath();
		setCurLocomotorNoSlowDownAsApproachingDest(TRUE);
		Bool ok = computePath(pathServices, &tmp);
		if (m_path==nullptr) return false;
		if (asRA3( CSE_LOGIC_ENV("CSE_RA3_CONTACT_PATH_OLD") ))
		{
			// (786C80 -> 558D20, 6967B0, E1) its end within 40 of the target's edge: on to the place itself. However short it is, it is a
			// way there. CSE_RA3_CONTACT_PATH_OLD=1: its end within 30 put on the place, and one shorter than 10 is none, as before
			// (E1) only of a path that comes in the call, a straight one (786940 -> 7866A0): one that is searched for comes later, by itself (6B4160
			// -> 70D310), and ends where the search does. CSE_RA3_CONTACT_APPEND_OLD=1: of that too, as before
			if (!m_ra3PathStraight && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_CONTACT_APPEND_OLD") ))
				return ok;
			const PathNode *last = m_path->getLastNode();
			const Coord3D &his = victim != nullptr ? *victim->getPosition() : *victimPos;
			const Real fromX = his.x - last->getPosition()->x, fromY = his.y - last->getPosition()->y;
			if (sqrtf( fromX * fromX + fromY * fromY ) - (victim != nullptr ? victim->getGeometryInfo().getBoundingCircleRadius() : 0.0f) <= 40.0f)
				m_path->appendNode( victimPos, last->getLayer() );
			return ok;
		}
		Real dx, dy;
		dx = victimPos->x - m_path->getLastNode()->getPosition()->x;
		dy = victimPos->y - m_path->getLastNode()->getPosition()->y;
		if (sqr(dx)+sqr(dy) < sqr(PATHFIND_CELL_SIZE_F*3)) {
			if (m_path)
			{
				m_path->updateLastNode(victimPos); // jam in the coordinates of the target.
			}
		}
		dx = source->getPosition()->x - m_path->getLastNode()->getPosition()->x;
		dy = source->getPosition()->y - m_path->getLastNode()->getPosition()->y;
		if (sqr(dx)+sqr(dy) < sqr(PATHFIND_CELL_SIZE_F)) {
			// Very short path - we can't get to the goal.
			destroyPath();
			return false;
		}
		//CRCDEBUG_LOG(("RA3AIUpdateInterface::computeAttackPath() is contact weapon"));
		return ok;
	}


	// (786C80 -> 6B3580, E1: +0x24) a search's: the target's place as it was asked for, though the target may have gone on, or be gone
	Coord3D localVictimPos = asked ? m_ra3RequestedPlace : ra3AttackPlace( victim, victimPos != nullptr ? *victimPos : *victim->getPosition() );

	if (getObject()->isAboveTerrain() && !landBound && !asked)
	{
		// for now, airborne objects don't pathfind
		// build a trivial one-node path containing destination

		// CustomSageEngine (rules 4, S-E3 = SM-13 W-7; r27 C section 8, E1: 786C80 12464-12476 / 12494-12516 / 12568-12684 /
		// 12698-12722; r34 B R34-18, E1 + E2: 7870FB-787186, 600B10) a circling jet on the winged mover (ra3CirclePathOn):
		// 1. a path in hand of two points that ends there (within 0.5) is kept (787186's end); any other is made anew, done or not: the
		//    test at 786CA5 is of a node with a number of its own (+32), which none of ours has. CSE_RA3_CIRCLE_REMAKE_OLD=1: one not done
		//    yet (the mover's cursor short of the last segment) is kept, as before;
		// 2. no "in range: no move" (vt+592 skips it), no approach point;
		// 3. T = the target's place (localVictimPos: a bridge's attack point, z the layer's height there), S = its XY at T.z;
		// 4. trail = max(1, AttackPathTrailDistance); XY |T - S| <= 50: E = T + (cos, sin of its heading) x trail (off the
		//    map: T minus that), the path [S, E]; else E = T + unit(T - S) x k x trail, k = a logic random value in
		//    MinScale .. MaxScale (none drawn when MaxScale - MinScale <= 0: MaxScale, 600B10), the path [S, T, E] (E off the
		//    map: [S, T]). (Not here: the ring that those on their way out of a combined unit start from, status 136
		//    EXITING_COMBINED. No object of Red Alert 3 or Uprising combines: no CombinedInfo module and no Combine power in their data);
		// 5. the curve the locomotor's (ra3NewPath, 6AD3A0 for WINGS), as every path here;
		// 6. done, 811FC0's 1 -> 1 asks again (the next run). The firing is the weapon set's (F3 stand-in 3).
		// CSE_RA3_W_ATTACKPATH_OLD=1: as below ([itself, target])
		if (RA3AIUpdateInterface::ra3CirclePathOn(source))
		{
			const Bool ra3Remakes = asRA3( CSE_LOGIC_ENV("CSE_RA3_CIRCLE_REMAKE_OLD") );
			if (!ra3Remakes && m_path != nullptr && ra3 != nullptr && ra3->m_ra3Mover != nullptr && ra3->m_ra3Mover->madeFrom(m_path))
			{
				const RA3MoverPath &mp = ra3->m_ra3Mover->getPath();
				const Int at = mp.cursor() >= 0 ? mp.cursor() : mp.head();
				if (at >= 0 && mp.node(at).next >= 0 && mp.node(at).next != mp.tail())
					return TRUE;
			}
			const Coord3D T = localVictimPos;
			Coord3D S = *source->getPosition();
			S.z = T.z;
			RA3Locomotor *ra3Loco = ra3 != nullptr ? ra3->getRA3CurLocomotor() : nullptr;
			Real trail = ra3Loco != nullptr ? ra3Loco->getRA3AttackPathTrailDistance() : 0.0f;
			if (trail < 1.0f)
				trail = 1.0f;
			Region3D extent;
			TheTerrainLogic->getExtent(&extent);
			auto onMap = [&extent](const Coord3D &c) { return c.x >= extent.lo.x && c.x <= extent.hi.x && c.y >= extent.lo.y && c.y <= extent.hi.y; };
			const Real tx = T.x - S.x, ty = T.y - S.y;
			const Real d2 = tx * tx + ty * ty;
			Coord3D E = T;
			Bool viaT = TRUE;
			if (d2 <= 50.0f * 50.0f)
			{
				const Real h = source->getOrientation();
				E.x = T.x + Cos(h) * trail;
				E.y = T.y + Sin(h) * trail;
				if (!onMap(E))
				{
					E.x = T.x - Cos(h) * trail;
					E.y = T.y - Sin(h) * trail;
				}
				viaT = FALSE;
			}
			else
			{
				const Real lo = ra3Loco != nullptr ? ra3Loco->getRA3AttackPathTrailMinScale() : 1.0f;
				const Real hi = ra3Loco != nullptr ? ra3Loco->getRA3AttackPathTrailMaxScale() : 1.0f;
				const Real k = hi - lo > 0.0f ? GameLogicRandomValueReal(lo, hi) : hi;
				const Real d = sqrtf(d2);
				E.x = T.x + tx / d * k * trail;
				E.y = T.y + ty / d * k * trail;
				if (!onMap(E))
					E = T;
			}
			if (ra3Remakes && m_path != nullptr && m_path->getFirstNode() != nullptr)
			{
				const PathNode *second = m_path->getFirstNode()->getNextOptimized();
				if (second != nullptr && second->getNextOptimized() == nullptr && sqr( E.x - second->getPosition()->x ) + sqr( E.y - second->getPosition()->y ) < 0.25f)
					return TRUE;
			}
			destroyPath();
			m_path = Path::create();
			if (!viaT || E.x != T.x || E.y != T.y)
				m_path->prependNode( &E, LAYER_GROUND );
			if (viaT)
				m_path->prependNode( &T, LAYER_GROUND );
			m_path->prependNode( &S, LAYER_GROUND );
			for (PathNode *node = m_path->getFirstNode(); node != nullptr && node->getNext() != nullptr; node = node->getNext())
				node->setNextOptimized(node->getNext());
			if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
				TheAI->pathfinder()->setDebugPath(m_path);
			static const Bool w7Log = getenv("CSE_RA3_W_ATTACKPATH_LOG") && getenv("CSE_RA3_W_ATTACKPATH_LOG")[0] == '1';
			if (w7Log)
				fprintf(stderr, "[w7] f%u %u %s: from %.1f %.1f via %s %.1f %.1f to %.1f %.1f (trail %.1f)\n", TheGameLogic->getFrame(),
					(unsigned)source->getID(), source->getTemplate()->getName().str(), S.x, S.y, viaT ? "T" : "-", T.x, T.y, E.x, E.y, trail);
			ra3StampPath( FALSE );	// (786C80, E2: it does not write AI+0x17C)
			m_blockedFrames = 0;
			m_isBlockedAndStuck = FALSE;
			if (ra3Loco != nullptr)
				ra3Loco->ra3NewPath(getObject(), m_path);
			// (70D310) handed over as any other
			if (ra3ExactEndLate())
				ra3ExactEnd();
			if (ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ATTACK_SCAN_OLD") ) && ra3AsksRoom())
				TheAI->pathfinder()->moveAllies(getObject(), m_path);
			return TRUE;
		}

		// CustomSageEngine (Red Alert 3, test10 D2; IDA round 16, 16.2.2: 82B930): an aircraft that circles for its attack (JetAIUpdate
		// CirclesForAttack: the Hammer tank's leeched drone) flies at its target itself, not at a point its weapon's range
		// short of it (test10: straight at it, heading 50 degrees, the target at 44), and fires as it passes
		// (AIAttackApproachTargetState). CSE_RA3_CIRCLES_PATH_OLD=1: at that point, as before
		const Bool circlesPathOld = CSE_LOGIC_ENV("CSE_RA3_CIRCLES_PATH_OLD") && CSE_LOGIC_ENV("CSE_RA3_CIRCLES_PATH_OLD")[0] == '1';
		const RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI(this);
		const Bool atTarget = TheGlobalData->m_ra3Only && !circlesPathOld && jet && jet->friend_ra3CirclesForAttack() &&
		                      hasCurLocomotor() && getCurLocomotorMinSpeed() > 0;
		if (!atTarget)
			weapon->computeApproachTarget(getObject(), victim, &localVictimPos, 0, localVictimPos);
		//DEBUG_ASSERTCRASH(weapon->isGoalPosWithinAttackRange(getObject(), &localVictimPos, victim, victimPos, nullptr),
		//	("position we just calced is not acceptable"));

		// First, see if our path already goes to the destination.
		if (m_path)
		{
			PathNode *startNode, *closeNode = nullptr;
			startNode = m_path->getFirstNode();
			closeNode = startNode->getNextOptimized();
			if (closeNode && closeNode->getNextOptimized()==nullptr) {
				Real dxSqr = localVictimPos.x - closeNode->getPosition()->x;
				dxSqr *= dxSqr;
				Real dySqr = localVictimPos.y - closeNode->getPosition()->y;
				dySqr *= dySqr;
				if (dxSqr+dySqr<0.25f)
				{
					return TRUE;
				}
			}
		}
		// destroy previous path
		destroyPath();
		m_path = Path::create();
		m_path->prependNode( &localVictimPos, LAYER_GROUND );
		Coord3D pos = *getObject()->getPosition();
		pos.z = localVictimPos.z;
		m_path->prependNode( &pos, LAYER_GROUND );
		m_path->getFirstNode()->setNextOptimized(m_path->getFirstNode()->getNext());
		// (786C80, E1: 6AD3A0 for the appearance 4 alone) only a WINGS one's attack path is rounded; a helicopter's is straight.
		// CSE_RA3_ATTACKPATH_STRAIGHT_OLD=1: both, as before
		if (ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ATTACKPATH_STRAIGHT_OLD") ) && getRA3CurLocomotor() != nullptr
			&& getRA3CurLocomotor()->getLocomotorTemplate()->getRA3Appearance() != RA3_APP_WINGS)
			RA3Path::of(m_path)->ra3KeepAsIs();
		if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
		{
			TheAI->pathfinder()->setDebugPath(m_path);
		}
	}
	else
	{
		// (70D310, E1) the path in hand is dropped for a new one alone (ra3AttackSearchAlone)
		Path *ra3Held = ra3AttackSearchAlone() ? m_path : nullptr;
		const Bool ra3HeldPartial = m_ra3PathPartial, ra3HeldOfAttack = m_ra3PathOfAttack, ra3HeldOfSafe = m_ra3PathOfSafe;
		const LocoGoalType ra3HeldGoalType = m_locomotorGoalType;
		const Coord3D ra3HeldGoalData = m_locomotorGoalData;
		if (ra3Held != nullptr)
			m_path = nullptr;
		// destroy previous path
		destroyPath();

		TheAI->pathfinder()->setIgnoreObstacleID( getIgnoredObstacleID() );

		// compute a ground-based path
		RA3AsAsked asAsked( *this, FALSE );
		if (m_ra3FromRequest && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_REQUEST_WEAPON_OLD") ))
			RA3Pathfinder::get()->ra3SetAskedWeapon( m_ra3RequestedWeapon );
		m_path = pathServices->findAttackPath( getObject(), getPathfindLocoProps(), ra3PathFrom(),
			victim, &localVictimPos, weapon);
		RA3Pathfinder::get()->ra3SetAskedWeapon( nullptr );
		asAsked.end();
		if (ra3Held != nullptr)
		{
			if (m_path == nullptr)
			{
				m_path = ra3Held;
				m_ra3PathPartial = ra3HeldPartial;
				m_ra3PathOfAttack = ra3HeldOfAttack;
				m_ra3PathOfSafe = ra3HeldOfSafe;
				m_locomotorGoalType = ra3HeldGoalType;
				m_locomotorGoalData = ra3HeldGoalData;
				m_ra3Push.blockCount = 0;
				m_ra3Push.blockedMark = FALSE;
				TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
				return FALSE;
			}
			deleteInstance( ra3Held );
		}
		if (m_path) {
			Coord3D goal = *m_path->getLastNode()->getPosition();
			// (23) Red Alert 3's own search may give a partial path (6B24E0): kept as it is
			const Bool ra3Own = RA3Pathfinder::ra3AttackSearchOn()
				&& RA3Pathfinder::get()->ra3Grid20On(getObject(), getLocomotorSetValidSurfaces(), TRUE);
			if (!ra3Own && !weapon->isGoalPosWithinAttackRange(getObject(), &goal, victim, &localVictimPos)) {
				// We didn't actually find a path we can attack from. [8/14/2003]
				// If the move is a short distance, just do a find closest path to our current
				// position.  This will unstack us if we are on top of another unit. jba.
				Coord3D objPos = *getObject()->getPosition();
				goal.sub(objPos);
				if (goal.length()<3*PATHFIND_CELL_SIZE_F) {
					destroyPath();
					TheAI->pathfinder()->adjustDestination(getObject(), getPathfindLocoProps(), &objPos);
					m_path = pathServices->findClosestPath(getObject(), getPathfindLocoProps(), getObject()->getPosition(),
								&objPos, false, 0.2f, true );
				}
				if (m_path==nullptr) {
					return false;
				}
			}
			goal = *m_path->getLastNode()->getPosition();
			if (!ra3Own)	// (23: doPathfind claims it, unless partial)
				TheAI->pathfinder()->updateGoal(getObject(), &goal, TheTerrainLogic->getLayerForDestination(&goal));
			const Bool attackReverseOld = CSE_LOGIC_ENV("CSE_RA3_ATTACK_REVERSE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ATTACK_REVERSE_OLD")[0] == '1';
			RA3Locomotor *ra3Loco = ra3 != nullptr ? ra3->getRA3CurLocomotor() : nullptr;
			if (!attackReverseOld && CustomSageRules::ruleSetOf(getObject()) == CustomSageRules::RULESET_RA3 && ra3Loco &&
			    ra3Loco->ra3CanReverseMove() && !RA3Mover::handles(getObject(), ra3Loco))
			{
				const Coord3D *me = getObject()->getPosition();
				const Real fx = Cos(getObject()->getOrientation()), fy = Sin(getObject()->getOrientation());
				const Real tx = localVictimPos.x - me->x, ty = localVictimPos.y - me->y;
				const Real gx = goal.x - me->x, gy = goal.y - me->y;
				const Real gLen = sqrtf(gx * gx + gy * gy);
				if (fx * tx + fy * ty > 0.0f && gLen > 0.0f && (fx * gx + fy * gy) / gLen < -0.70710677f)
				{
					if (ra3 != nullptr) ra3->m_ra3ReverseMove = TRUE;
					// CSE_RA3_ATTACK_REVERSE_LOG=1: which and where (only printed)
					static const Bool reverseLog = getenv("CSE_RA3_ATTACK_REVERSE_LOG") && getenv("CSE_RA3_ATTACK_REVERSE_LOG")[0] == '1';
					if (reverseLog)
						fprintf(stderr, "[ra3atkrev] f%u %s %u at %.0f %.0f: backwards to %.0f %.0f (target at %.0f %.0f)\n", TheGameLogic->getFrame(),
							getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), me->x, me->y, goal.x, goal.y,
							localVictimPos.x, localVictimPos.y);
				}
			}
			if (m_path->getBlockedByAlly() && !ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ATTACK_SCAN_OLD") ))
			{
	 			if( ra3AsksRoom())// If I don't collide with things, I don't need to tell them to get out of the way
					TheAI->pathfinder()->moveAllies(getObject(), m_path);
			}
			if (ra3Own && ra3ExtendsAttacks())
			{
				m_ra3PathVictim = victim != nullptr ? victim->getID() : INVALID_ID;
				ra3NotePathRequest();
				ra3NoteAttackPath( localVictimPos );
			}
		}
		TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
	}

	ra3StampPath( FALSE );

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	//CRCDEBUG_LOG(("RA3AIUpdateInterface::computeAttackPath() done"));
	// CustomSageEngine (IDA round 14, 14.4.1) Red Alert 3: a path with straight lines stops it if too sharp a step ahead
	if (m_path && ra3 != nullptr && ra3->getRA3CurLocomotor())
		ra3->getRA3CurLocomotor()->ra3NewPath(getObject(), m_path);
	if (ra3ExactEndLate())
		ra3ExactEnd();
	// (70D310 -> 70CD00, E1) those on any new path are asked to make room, once it has its curve: 70CD00 itself says by whom.
	// CSE_RA3_ATTACK_SCAN_OLD=1: of a search's that goes through a friend alone, before its curve, as before
	if (m_path && ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ATTACK_SCAN_OLD") ) && ra3AsksRoom())
		TheAI->pathfinder()->moveAllies(getObject(), m_path);
	if (m_path)
		return TRUE;

	return FALSE;
}



//-------------------------------------------------------------------------------------------------
/// the engine's own question. Red Alert 3's units do not look here: their target choosers do (837E90), each frame, and this is what they have
/// (6FC780). CSE_RA3_CHOOSER_OLD=1, and Command & Conquer 3's games: ra3OldNextMoodTarget
Object *RA3AIUpdateInterface::getNextMoodTarget( Bool calledByAI, Bool calledDuringIdle, Real scanRadius, PartitionFilter *filter )
{
	return RA3TargetRecord::on() ? ra3ChosenTarget() : ra3OldNextMoodTarget( calledByAI, calledDuringIdle, scanRadius, filter );
}

//-------------------------------------------------------------------------------------------------
SupplyTruckAIInterface *RA3AIUpdateInterface::getSupplyTruckAIInterface()
{
	return RA3OreMinerBehavior::of(getObject());
}

const SupplyTruckAIInterface *RA3AIUpdateInterface::getSupplyTruckAIInterface() const
{
	return RA3OreMinerBehavior::of(getObject());
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::destroyPath()
{
	m_ra3PathPartial = FALSE;
	m_ra3PathOfAttack = FALSE;
	m_ra3PathOfSafe = FALSE;
	deleteInstance(m_path);
	m_path = nullptr;
	m_waitingForPath = FALSE;
	m_isAttackPath = FALSE;
	setLocomotorGoalNone();
	// (6EFA70, E1) AI+0x43A off with it. CSE_RA3_DROPPATH_MARK_OLD=1: not, as before
	if (ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_DROPPATH_MARK_OLD") ))
		m_ra3Push.blockedMark = FALSE;
}

void RA3AIUpdateInterface::friend_startingMove()
{
	m_ra3MoveEndKeep = FALSE;
	m_ra3MoveEndDropped = FALSE;
	// (76D470, E1) one that circles leaves its ring here. Its callers have their way already (8136B0); ours is called too before one that is waited for has
	// come: then it circles on till 86 begins. CSE_RA3_RING_LEFT_AT_START_OLD=1: at its first step
	if (m_ra3CurLocomotor != nullptr && m_path != nullptr && asRA3( CSE_LOGIC_ENV("CSE_RA3_RING_LEFT_AT_START_OLD") ))
		m_ra3CurLocomotor->ra3HoldForget();
	AIUpdateInterface::friend_startingMove();
}

void RA3AIUpdateInterface::friend_endingMove()
{
	m_ra3MoveEndKeep = FALSE;
	m_ra3MoveEndDropped = FALSE;
	m_ra3SentAside = FALSE;
	AIUpdateInterface::friend_endingMove();
	RA3Push::onMoveEnd(getObject());
}

//-------------------------------------------------------------------------------------------------
/// 6D93C0 (E1): none without a place; else 6AF940 from where it is
Bool RA3AIUpdateInterface::isPathAvailable( const Coord3D *destination ) const
{
	if (destination == nullptr)
		return FALSE;
	const Coord3D *from = getObject()->getPosition();
	return RA3Pathfinder::ra3GZQuick2New()
		? RA3Pathfinder::get()->ra3QuickReach( "isPathAvailable", getObject(), getPathfindLocoProps(), from, destination )
		: TheAI->pathfinder()->gzNotedQuick( "AIUpdateInterface::isPathAvailable", getPathfindLocoProps(), from, destination );	// (GZ2)
}

//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
/// (CustomSageEngine, round 26 D 26.4.2: Red Alert 3's 6EFC10 = not on an air surface, not HELD (disabled bit 3), its movement group
/// not 8; ours does not look at HELD: noted, not changed, no scenario meets it. Round 27 C 27.2.7, E1 + E2: 6EFC10 =
/// AI+528 (the current locomotor set's Surfaces bits) != AIR (8), the locomotor's Surfaces (the copy at the mover's +4
/// record's +8) without AIR, and not HELD (Object+620 bit 3))
/// CustomSageEngine (rules 4, E148 12-04, GOA-1 release list) the factory's HELD (a new unit's JustBuiltTime: timed, with MC JUST_BUILT, not
/// contained) is not "held" for moving: the original's units move out through it (R44A-13 / R45B-7 E3). CSE_RA3_JUSTBUILT_HELD_OLD=1:
/// as before
/// (E255 12-13, the fourth cycle's no. 5: EXIT_HELD_CLEAR; R51-88, r51_result_C-cont, E2 + E3: 7BB3F4 sets the HELD, 7B6A00 clears it at
/// 7B6FF7 in the same call, before the exit path's command) with CSE_RA3_EXIT_HELD_CLEAR_OLD unset the exit clears it in its frame
/// (QueueProductionExitUpdate::exitObjectViaDoor) and this list meets no factory HELD: kept as that switch's old way
static Bool ra3TimedHeldMoves( const Object *obj )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_JUSTBUILT_HELD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1') && obj->getDisabledUntil( DISABLED_HELD ) != FOREVER &&
		   obj->getContainedBy() == nullptr && obj->getDrawable() != nullptr &&
		   obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_JUST_BUILT );
}

Bool RA3AIUpdateInterface::canMoveWhileHeld() const
{
	return ra3TimedHeldMoves( getObject() );
}

Bool RA3AIUpdateInterface::givesWayWhenAsked() const
{
	return ra3YieldOn();
}

/// the freeze is Red Alert 3's SUBDUED: it does not hold what is inside
Bool RA3AIUpdateInterface::subduedHoldsPassengers() const
{
	return !RA3ObjectExtension::freezeTypeOn();
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::isNewOrderFromAI() const
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	// CustomSageEngine (Red Alert 3, 2026-11-04): the skirmish AI player's move (RA3Orders, ORIGIN_AI_PLAYER: a team gathering,
	// retreating home, guarding) is an order, as a player's or a script's: before, it came here as CMD_FROM_AI and, the
	// unit being busy, was taken for a state's own move: a temporary move for 20 seconds, after which the unit went back
	// to its old order (aitransport on Secret Shrine: the conscripts retreating home turned back to their attack-move at
	// bridge 7, 20 s after the retreat, and went to and fro). Original (IDA round 20 A, 20.13.1): 883210 sends 501 + 532;
	// 4F23E0 handles 532 / 533 / 534 / 566 / 568 the same for every player through the player's order manager; no timer
	// (E1). The team senders 896980 / 8BC2C0 are E2 (their bodies not exported: whether they give or call off orders of
	// their own is round 21's). (Until round 20 a stand-in, our inference from that bounce.) Red Alert 3's rule set only.
	// CSE_RA3_AI_MOVE_TEMP_OLD=1: as before
	const Bool s_aiMoveTempOld = CSE_LOGIC_ENV("CSE_RA3_AI_MOVE_TEMP_OLD") && CSE_LOGIC_ENV("CSE_RA3_AI_MOVE_TEMP_OLD")[0] == '1';
	const Bool aiPlayerOrder = !s_aiMoveTempOld && RA3Orders::givingAIPlayerOrder()
		&& CustomSageRules::ruleSetOf(getObject()) == CustomSageRules::RULESET_RA3;
	// (rules 4, e21_amove; the coordinator 11-14) a unit's ability sending it into its range (RA3SpecialAbilityUpdate's
	// "into range first": RA3Orders::aiAbilityApproach) is an order too, not a state's own move. A unit just out of its
	// factory (7 AIFollowExitProductionPathState) went on the 20 s temporary move, then 7 took it back to the exit path's
	// end, and the ability, which sends its move again only to a unit not moving, never did: a nanocore 512 from its place
	// to the game's end, the AI's new MCV driving back to the war factory's exit until it gave up (e20a). Reached
	// from RA3SpecialAbilityUpdateOld.inl alone: 1.12's ability moves its unit by its own machine (state 96), no order. (c50, the coordinator 11-15) new by
	// default: old at first (with it ai2 forked and its third refinery was bombed, line 13), the other half of that was the AI's
	// miners left idle after a dodge (RA3AIPlayer::updateHarvesters, c50); both new, ai2 passes (e23e). CSE_RA3_ABILITY_MOVE_OLD=1,
	// or not rules 4: as before
	const char *abilityMoveOld = CSE_LOGIC_ENV("CSE_RA3_ABILITY_MOVE_OLD");
	const Bool abilityOrder = !(abilityMoveOld != nullptr && abilityMoveOld[0] == '1') && RA3Orders::givingAbilityApproach()
		&& (CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::has(CustomSageRules::FEATURE_RA3_STATE_MACHINE));
	const char *droneIdleOld = CSE_LOGIC_ENV("CSE_RA3_DRONE_DETACH_IDLE_OLD");
	const Bool droneModuleOrder = !(droneIdleOld != nullptr && droneIdleOld[0] == '1') && RA3Orders::givingAttachOrSlaveOrder()
		&& TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
	return aiPlayerOrder || abilityOrder || droneModuleOrder;
}

//-------------------------------------------------------------------------------------------------
/** command 5, stop: +140, 721AD0 (E1). Not for a PROJECTILE, nor for one PARKED_AT_AIRFIELD (status 173), nor for one whose
	StrafeAreaUpdate says CANNOT_IDLE (aiDoCommand's test: RA3StrafeAreaUpdate::ra3IgnoresIdle). Those inside lose their targets, but for
	one whose goal is this one; they are not told to stop. The root cleared, state 0; MOVING and BACKING_UP off; AI+80.
	Not here: a contain that is a squad's (+132) is asked for its men only while this one attacks: Red Alert 3 has no squads.
	CSE_RA3_STOP_PARKED_OLD=1: a parked one stops too. CSE_RA3_STOP_RIDERS_OLD=1: those inside are told to stop.
	CSE_RA3_STOP_LOOKS_OLD=1: the model conditions as the states leave them */
void RA3AIUpdateInterface::privateIdle( CommandSourceType cmdSource )
{
	Object *me = getObject();
	if (RA3OreMinerBehavior *ra3Miner = RA3OreMinerBehavior::of(me))
		ra3Miner->onPrivateIdle(cmdSource);
	if (me->isKindOf(KINDOF_PROJECTILE))
		return;
	static const Int parked = RA3WeaponStatuses::statusIndex("PARKED_AT_AIRFIELD");
	if (parked >= 0 && RA3WeaponStatuses::isOn(me, parked) && asRA3(CSE_LOGIC_ENV("CSE_RA3_STOP_PARKED_OLD")))
		return;
	const Bool ridersOld = !asRA3(CSE_LOGIC_ENV("CSE_RA3_STOP_RIDERS_OLD"));
	const ContainModuleInterface *contain = me->getContain();
	const ContainedItemsList *riders = contain != nullptr ? contain->getContainedItemsList() : nullptr;
	if (riders != nullptr && !ridersOld)
		for (Object *rider : *riders)
		{
			RA3AIUpdateInterface *its = RA3AIUpdateInterface::of(rider);
			if (its != nullptr && its->getGoalObject() != me)
				its->giveTarget(nullptr);
		}
	getStateMachine()->clear();
	getStateMachine()->setState( AI_IDLE );
	if (asRA3(CSE_LOGIC_ENV("CSE_RA3_STOP_LOOKS_OLD")))
	{
		me->clearModelConditionState(MODELCONDITION_MOVING);
		me->clearModelConditionState(MODELCONDITION_BACKING_UP);
	}
	setLastCommandSource( cmdSource );
	onStopOrder(cmdSource);
	if (riders != nullptr && ridersOld)
		for (Object *rider : *riders)
			if (AIUpdateInterface *its = rider != nullptr ? rider->getAI() : nullptr)
				its->aiIdle(cmdSource);
}

void RA3AIUpdateInterface::onStopOrder( CommandSourceType cmdSource )
{
	// CustomSageEngine (Allied Playtest-17 #3, CSE_RA3_DEFENSE_STOP_CLEAR_OLD: 0x00787500 -> 0x00717480(owner, 0), E1 + E2)
	// non-AI idle/stop commands clear main victim, all turret/slot-turret object & ground targets, and FORCE_ATTACKING.
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && cmdSource != CMD_FROM_AI)
	{
		const char *stopOld = CSE_LOGIC_ENV("CSE_RA3_DEFENSE_STOP_CLEAR_OLD");
		if (!(stopOld != nullptr && stopOld[0] == '1'))
		{
			Object *me = getObject();
			setCurrentVictim(nullptr);
			for (Int t = 0; t < MAX_TURRETS; ++t)
			{
				setTurretTargetObject((WhichTurretType)t, nullptr, FALSE);
				setTurretTargetPosition((WhichTurretType)t, nullptr);
			}
			if (RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(this))
			{
				ra3->ra3SetSlotTurretTargets(nullptr, FALSE);
				ra3->ra3SetSlotTurretTargetPositions(nullptr);
			}
			RA3WeaponStatuses::set(me, "FORCE_ATTACKING", FALSE);
			me->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_ATTACKING));
			// (717480 -> 6F8A20, E1: the targets, and whom a weapon aims at; a weapon's looks are its own machine's, 7C1C90) CSE_RA3_STOP_FIRE_LOOKS_OLD=1: the looks
			// go at once, in the middle of a shot
			if (!asRA3( CSE_LOGIC_ENV("CSE_RA3_STOP_FIRE_LOOKS_OLD") ) || !RA3Weapon::ra3MachineOn())
				RA3ObjectExtension::clearWeaponFiringConditions(me);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// (7EE570, 7EE5B0, E1) the ATTACKING set (12) is an aiming state's: on as it begins, the one before back as it ends (ra3AimEnterSet,
/// ra3AimExitSet). Nothing looks at it each frame. CSE_RA3_ATTACKSET_AIM_OLD=1: this does
UpdateSleepTime RA3AIUpdateInterface::updateAttackingLocomotorSet()
{
	return ra3AttackSetAimOn() ? UPDATE_SLEEP_FOREVER : ra3OldAttackingSet();
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIUpdateInterface::isMovingAwayFrom( Object *obj ) const
{
	const ObjectID id = obj->getID();
	if (ra3YieldOn())
		return ra3GivingWayTo(id);
	return m_stateMachine->aiStateTypeOf( m_stateMachine->getTemporaryState() ) == AI_MOVE_OUT_OF_THE_WAY && (m_moveOutOfWay1 == id || m_moveOutOfWay2 == id);
}

/** command 0x30, make way: +396, 755CD0 (E1). An asker; not a dead AI; may it be sent (717410); its +512 (a parked aircraft: no).
	In a formation (status 92) and idle (root 0): it does not, and the asker's AI+1084 is on: it goes through.
	In a squad's vehicle that does not attack: that one is told instead. Else the asker the last of the two it makes way for (AI+488, the one
	before AI+492); awake (+688); state 26, whose path has those in its way asked in turn (70CD00).
	Not in this function: the original also makes the asker its goal object (vt+60).
	CSE_RA3_WAY_INSIDE_OLD=1: what it is in is told, whatever that is. CSE_RA3_YIELD_OLD=1: ra3OldMoveAway.
	One that makes way for that asker already begins again (E3, round 28's trace, frame 25607: five asks of one scan, all carried out): 697FE0, 71C400 and
	the gate (77C090) look at 6D9590 themselves, 68BCB0 takes whoever is idle, and in 8 it is. CSE_RA3_WAIT_IDLE_OLD=1: it is refused here, as before */
void RA3AIUpdateInterface::privateMoveAwayFromUnit( Object *unit, CommandSourceType cmdSource )
{
	if (unit == nullptr || isAiInDeadState() || !mayBeSent() || !isAllowedToMoveAwayFromUnit())
		return;

	if (ra3YieldOn())
	{
		const ObjectID askerId = unit->getID();
		if (ra3GivingWayTo(askerId) && !asRA3(CSE_LOGIC_ENV("CSE_RA3_WAIT_IDLE_OLD")))
			return;
		if (getObject()->getFormationID() != NO_FORMATION_ID && m_stateMachine->aiStateTypeOf(m_stateMachine->getCurrentStateID()) == AI_IDLE)
		{
			if (RA3AIUpdateInterface *unitRA3 = RA3AIUpdateInterface::of(unit))
				unitRA3->getRA3PushState().yieldRefused = TRUE;
			return;
		}
		Object *container = getObject()->getContainedBy();
		if (container != nullptr && !asRA3(CSE_LOGIC_ENV("CSE_RA3_WAY_INSIDE_OLD")))
		{
			if (container->getAI())
				container->getAI()->aiMoveAwayFromUnit(unit, cmdSource);
			return;
		}
		m_moveOutOfWay2 = m_moveOutOfWay1;
		m_moveOutOfWay1 = askerId;
		wakeUpNow();
		const char *giveWayOld = CSE_LOGIC_ENV("CSE_RA3_GIVEWAY86_OLD");
		if (Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(giveWayOld != nullptr && giveWayOld[0] == '1'))
			m_stateMachine->setGoalObject(unit);	// (755CD0) the asker
		static const Bool s_log = (getenv("CSE_RA3_PUSH_LOG") && getenv("CSE_RA3_PUSH_LOG")[0] == '1') ||
			(getenv("CSE_FSM_LOG") && getenv("CSE_FSM_LOG")[0] == '1');
		if (s_log)
			fprintf(stderr, "[yield] f%u %u %s: command 48 from %u %s\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
				getObject()->getTemplate()->getName().str(), (unsigned)askerId, unit->getTemplate()->getName().str());
		if (!SageFsm::nativeRow(getObject(), RA3States::MOVE_OUT_OF_THE_WAY) && !plainStates112() && !ra3FindMoveAwayPath())
			return;
		m_stateMachine->setState(AI_MOVE_OUT_OF_THE_WAY);
		return;
	}

	ra3OldMoveAway(unit);
}

#include "RA3AIUpdateOrdersOld.inl"	// (the switches' old ways)

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::attackVictimNearPosition( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	Ra3DupOrderScope ra3Entry( RA3Pathfinder::ra3Rules4Game() && ra3DupModuleOn( "CSE_RA3_DUPCMD_MOD_ATKPOS_OLD" ) );
	aiAttackObject(victim, maxShotsToFire, cmdSource);
}

void RA3AIUpdateInterface::chooseWeaponForPosition( CommandSourceType cmdSource )
{
	const char *banzaiOverrideOld = CSE_LOGIC_ENV("CSE_RA3_BANZAI_GROUND_OVERRIDE_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	    !(banzaiOverrideOld != nullptr && banzaiOverrideOld[0] == '1'))
	{
		// (76EA80 chooses none; 7AD200 -> 79B8D0 -> 725530 as the weapon set runs, later in the frame, E1) its state asks for the reach of the one it had once
		// more. CSE_RA3_PLACE_CHOICE_ROUND_OLD=1 (and where the slots do not run one by one): at once
		if (asRA3( CSE_LOGIC_ENV("CSE_RA3_PLACE_CHOICE_ROUND_OLD") ) && ra3RunsSlotBySlot())
		{
			RA3WeaponSet::of( getObject() ).ra3ChooseForPlaceLater();
			return;
		}
		getObject()->chooseBestWeaponForTarget(nullptr, PREFER_MOST_DAMAGE, cmdSource);
	}

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
}

//-------------------------------------------------------------------------------------------------
/** (Uprising, ra3ep1_1.0.game 7FA6C4 -> 57AF80, E2) a command 0x1E as any other, a player's (source 0), remembered (its +88 is 1): refused by one that
	* takes no orders, kept while it may not run, and what it aimed at is let go of first. CSE_RAU_LURE_ORDER_OLD=1: its state at once */
Bool RA3AIUpdateInterface::rauGuardObject( Object *guarded )
{
	SageMachine *sage = dynamic_cast<SageMachine *>( getStateMachine() );
	if ( guarded == nullptr || sage == nullptr || sage->rowFor( RA3States::GUARD_OBJECT ) == nullptr || !sage->isNative( RA3States::GUARD_OBJECT ) )
		return FALSE;
	if ( asRA3( CSE_LOGIC_ENV("CSE_RAU_LURE_ORDER_OLD") ) )
	{
		const RA3Orders::AsCommand asCommand;
		aiGuardObject( guarded, GUARDMODE_NORMAL, CMD_FROM_PLAYER );
		return TRUE;
	}
	sage->clear();
	setLastCommandSource( CMD_FROM_PLAYER );	// (0x7FA6D8: source 0)
	sage->setGoalObject( guarded );
	sage->enterGameState( RA3States::GUARD_OBJECT );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::startEntering()
{
	// CustomSageEngine (rules 4, S-C1 = SM-07; IDA round 34 R34-41 sec. 1, E1: command 61 -> 796E70 -> setState(54)) the root's 54
	// MoveToGoalAndEnter where the machine has it native (RA3FsmTable: modes 7 / 3 / 12, unless CSE_RA3_ENTER54_OLD=1),
	// else 15 (AI_ENTER) as before
	if ( SageMachine *sage = dynamic_cast<SageMachine *>( getStateMachine() ) )
	{
		const SageFsm::StateDef *row = sage->rowFor( RA3States::MOVE_TO_GOAL_AND_ENTER );
		if ( row != nullptr && row->origClass != nullptr &&
		     ( strcmp( row->origClass, "UnitAIMoveToGoalAndEnterState" ) == 0 || strcmp( row->origClass, "AIMoveToPositionAndEnterState" ) == 0 ) &&
		     sage->isNative( RA3States::MOVE_TO_GOAL_AND_ENTER ) )
		{
			sage->enterGameState( RA3States::MOVE_TO_GOAL_AND_ENTER );
			return;
		}
	}
	getStateMachine()->setState( AI_ENTER );
}

/// command 0x17: +268, 721E60 (E1): may it be sent; the root cleared; the goal object; AI+80; state 14. (A miner sent to a node: its own
/// machine's, RA3OreMinerBehavior)
void RA3AIUpdateInterface::privateDock( Object *obj, CommandSourceType cmdSource )
{
	RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of(getObject());
	if (miner != nullptr && miner->onPrivateDock(this, obj, cmdSource))
		return;
	if (!mayBeSent())
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	startRoot( AI_DOCK, cmdSource );
}

//-------------------------------------------------------------------------------------------------
/** the place it attacks. The original's target record keeps one of its own (+112 1, +116: 6D5280): the order to attack a place gives it (76EA80),
	any target, or none, takes it away (831880, 835720). Ours is the goal of the root that attacks a place, the only one with no goal object.
	CSE_RA3_TARGET_POINT_OLD=1: also the last place of a target that is gone */
const Coord3D *RA3AIUpdateInterface::getCurrentVictimPos() const
{
	if (!getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING))
		return nullptr;
	const AIStateMachine *root = getStateMachine();
	const char *multi2Old = CSE_LOGIC_ENV("CSE_RA3_MULTITURRET_2PLUS_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !(multi2Old != nullptr && multi2Old[0] == '1') && root != nullptr &&
		getAIStateType() == AI_ATTACK_POSITION && const_cast<AIStateMachine *>(root)->getGoalObject() == nullptr)
		return root->getGoalPosition();
	if (asRA3(CSE_LOGIC_ENV("CSE_RA3_TARGET_POINT_OLD")) || m_currentVictimID != INVALID_ID)
		return nullptr;
	return root->getGoalPosition();
}

//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::wakeUpAndAttemptToTarget()
{
	if (ra3ScanTimerOn() || !isIdle())
		return;
	m_nextMoodCheckTime = TheGameLogic->getFrame();
	m_randomlyOffsetMoodCheck = TRUE;
}

/// not the original's: a target record's time runs on whatever its owner does (837E90, +24), and one without a record (AI+1156: no
/// TargetChooserData, 7B71A0) never looks. CSE_RA3_TURRET_TIMER_OLD=1: a new wait as it begins to idle
void RA3AIUpdateInterface::resetNextMoodCheckTime()
{
	const char *timerOld = CSE_LOGIC_ENV("CSE_RA3_TURRET_TIMER_OLD");
	if (ra3ScanTimerOn() || (timerOld == nullptr && asRA3(CSE_LOGIC_ENV("CSE_RA3_MOOD_RESET_OLD"))))
		return;
	ra3OldRestartLook();
}

Bool RA3AIUpdateInterface::canAutoAcquireWhileStealthed() const
{
	if (RA3InvisibilityManager::cc3On())
		return RA3Visibility::looksForTargets( getObject() ) || (getRA3AIUpdateModuleData()->m_autoAcquireEnemiesWhenIdle & AAS_Idle_Stealthed) != 0;
	if (RA3WeaponStatuses::hasFieldInvisibilityGrant( getObject() ))
		return TRUE;
	return CC3Stealth::isGranted( getObject() ) || (getRA3AIUpdateModuleData()->m_autoAcquireEnemiesWhenIdle & AAS_Idle_Stealthed) != 0;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (V3 of the comparison with the original): the player's order to let them out replaces what the
/// transport was doing: an attack stops (the original's test2: the IFV firing at the ground with its Peacekeeper was
/// silent once he got out; ours went on firing at the ground for 45 s, until its next order). CSE_RA3_EVACFIRE=1: as before
Bool RA3AIUpdateInterface::evacuationStopsAttack() const
{
	return !(CSE_LOGIC_ENV("CSE_RA3_EVACFIRE") && CSE_LOGIC_ENV("CSE_RA3_EVACFIRE")[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (787500's 61, 796E70, E1) the order to go in asks only whether the unit can move (717410), not whether it may go in there: one that may not walks
	* up to it and stops, the state on the way in (54, its child's 15) finds out. CSE_RA3_ENTER_UNASKED_OLD=1: who may not stays where he is */
static Bool asksBeforeEntering()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENTER_UNASKED_OLD");
	return !Sage::isRedAlert3Family() || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1');
}

/// CustomSageEngine (Command & Conquer 3, 5F2C13) a squad: it goes in itself, its members on their way after it
void RA3AIUpdateInterface::privateEnter( Object *obj, CommandSourceType cmdSource )
{
	Object *me = getObject();
	RA3HordeContain *horde = RA3HordeContain::of( me );
	if (horde == nullptr || !me->isMobile() || !RA3HordeContain::enterOn() || !RA3HordeContain::takesSquads( obj )
		|| !TheActionManager->canEnterObject( me, obj, cmdSource, DONT_CHECK_CAPACITY ))
	{
		if (!me->isMobile() || obj == nullptr)
			return;
		if (asksBeforeEntering() && !TheActionManager->canEnterObject( me, obj, cmdSource, DONT_CHECK_CAPACITY ))
			return;
		getStateMachine()->clear();
		getStateMachine()->setGoalObject( obj );
		// (796E70, E1: AI+400 and AI+1082 are 0) it is not blocked any more. CSE_RA3_ENTER_BLOCKED_OLD=1: as blocked as it was
		if (asRA3( CSE_LOGIC_ENV("CSE_RA3_ENTER_BLOCKED_OLD") ))
			clearBlocked();
		setLastCommandSource( cmdSource );
		startEntering();
		RA3JetAIUpdate::ra3CallTransport( me, obj, cmdSource );
		return;
	}
	if (!horde->mayEnter( obj ))
		return;
	getStateMachine()->clear();
	getStateMachine()->setState( AI_IDLE );
	setLastCommandSource( cmdSource );
	horde->enter( obj, cmdSource );
	// (52's success: 79, inside)
	SageMachine *sage = dynamic_cast<SageMachine *>( getStateMachine() );
	if (me->getContainedBy() != nullptr && sage != nullptr && sage->isNative( RA3States::GARRISONED ))
		sage->enterGameState( RA3States::GARRISONED );
}
