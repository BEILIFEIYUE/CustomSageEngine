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

// RA3ScriptsOldActions.inl -- part of RA3Scripts.cpp: what only the older switches still reach (GGC_RA3_SCRIPT_OPS_OLD=1, GGC_RA3_SCRIPT_SEQ_OLD=1 ..): actions as they
// were before they were checked against 1.12, sequences by distances and times, the partner's units without a computer of his own.

void advanceSequentialRun(ActiveSeqRun &run)
{
	MapScriptState &st = state();
	Player *savedSidePlayer = st.currentSidePlayer;
	AsciiString savedSeqUnit = st.currentSeqUnitName;
	Team *savedSeqTeam = st.currentSeqTeam;
	st.currentSidePlayer = run.sidePlayer;
	st.currentSeqUnitName = run.unitName;
	st.currentSeqTeam = run.team;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	while (run.nextAction)
	{
		if (run.waitKind != ActiveSeqRun::WAIT_NONE)
		{
			bool doneWaiting = false;
			if (run.waitKind == ActiveSeqRun::WAIT_IDLE_FRAMES)
			{
				doneWaiting = (now >= run.waitStartedFrame + run.waitIdleFrames);
			}
			else
			{
				Object *u = resolveUnit(run.unitName);
				if (!u || u->isEffectivelyDead())
				{
					if (run.team)
					{
						bool anyBusy = false;
						for (DLINK_ITERATOR<Object> it = run.team->iterate_TeamMemberList(); !it.done(); it.advance())
						{
							Object *m = it.cur();
							if (m && !m->isEffectivelyDead() && isUnitBusyInSequentialScript(m) && now <= run.waitStartedFrame + 900)
							{
								anyBusy = true;
								break;
							}
						}
						doneWaiting = (now > run.waitStartedFrame) && (!anyBusy || (now > run.waitStartedFrame + 900));
					}
					else
					{
						doneWaiting = true;
					}
				}
				else if (run.waitKind == ActiveSeqRun::WAIT_ABILITY_FINISH)
				{
					// Retail SeqScript_advanceAll (0x005AE550): waits at least one tick and until the sequential unit's AI
					// and active SpecialPower/SpecialAbility update (e.g. Bullfrog EjectPassengers man-cannon) finish.
					doneWaiting = (now > run.waitStartedFrame)
						&& (!isUnitBusyInSequentialScript(u) || (now > run.waitStartedFrame + 900));
				}
				else if (run.waitKind == ActiveSeqRun::WAIT_EXIT_CONTAINER)
				{
					doneWaiting = (u->getContainedBy() == nullptr);
				}
				else if (run.waitKind == ActiveSeqRun::WAIT_MOVE_FINISH)
				{
					const Coord3D pos = effectiveObjectPosition(u);
					const Real dx = pos.x - run.waitGoal.x;
					const Real dy = pos.y - run.waitGoal.y;
					const AIUpdateInterface *ai = u->getAI();
					const bool idle = (ai == nullptr || ai->isIdle()) && (now > run.waitStartedFrame + 1);
					doneWaiting = (dx * dx + dy * dy <= 30.0f * 30.0f) || idle || (now > run.waitStartedFrame + 450);
				}
				else if (run.waitKind == ActiveSeqRun::WAIT_WAYPOINT_PATH)
				{
					const Coord3D pos = effectiveObjectPosition(u);
					const Real dx = pos.x - run.waitGoal.x;
					const Real dy = pos.y - run.waitGoal.y;
					const AIUpdateInterface *ai = u->getAI();
					const bool idle = (ai == nullptr || ai->isIdle()) && (now > run.waitStartedFrame + 2);
					doneWaiting = (dx * dx + dy * dy <= 35.0f * 35.0f) || idle || (now > run.waitStartedFrame + 900);
				}
			}
			if (!doneWaiting)
				break;
			run.waitKind = ActiveSeqRun::WAIT_NONE;
		}

		const RA3ScriptAction *act = run.nextAction;
		run.nextAction = act->getNext();
		if (!actionRuns(act))
			continue;
		Coord3D goal = {0.0f, 0.0f, 0.0f};
		const ActiveSeqRun::WaitKind wk = executeSingleRA3Action(act, &goal);
		if (wk != ActiveSeqRun::WAIT_NONE && run.nextAction != nullptr)
		{
			run.waitKind = wk;
			run.waitGoal = goal;
			run.waitStartedFrame = now;
			if (wk == ActiveSeqRun::WAIT_IDLE_FRAMES)
				run.waitIdleFrames = static_cast<UnsignedInt>(std::max(0.0f, goal.x));
			break;
		}
	}

	st.currentSidePlayer = savedSidePlayer;
	st.currentSeqUnitName = savedSeqUnit;
	st.currentSeqTeam = savedSeqTeam;
}

void updateSequentialRuns()
{
	std::vector<ActiveSeqRun> &runs = state().activeSeqRuns;
	for (size_t i = 0; i < runs.size();)
	{
		advanceSequentialRun(runs[i]);
		if (runs[i].nextAction == nullptr && runs[i].waitKind == ActiveSeqRun::WAIT_NONE)
			runs.erase(runs.begin() + static_cast<ptrdiff_t>(i));
		else
			++i;
	}
}

void transferObjectTeamPreservingScriptMove(Object *u, Team *newTeam)
{
	if (!u || !newTeam)
		return;
	const MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const AIUpdateInterface *aiBefore = u->getAIUpdateInterface();
	const bool wasBusy = aiBefore && !aiBefore->isIdle();

	u->setTeam(newTeam);
	refreshObjectTeamAppearance(u);

	// Object::setTeam -> Object::onCapture calls aiIdle(CMD_FROM_AI) when transferring across non-allied players
	// (e.g. PlyrCivilian -> Player_1 right after MOVE_NAMED_UNIT_TO in Lesson 1 Donut Shop Peacekeeper 04..12 Exit).
	auto it = st.lastScriptMoveGoals.find(u->getID());
	if (it != st.lastScriptMoveGoals.end() && (wasBusy || it->second.second == now))
	{
		if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			if (ai->isIdle())
				ai->aiMoveToPosition(&it->second.first, CMD_FROM_SCRIPT);
	}
}

void contextSensitiveAttackUnit(Object *attacker, Object *target)
{
	if (!attacker || attacker->isEffectivelyDead() || !target || target->isEffectivelyDead())
		return;
	AIUpdateInterface *ai = attacker->getAIUpdateInterface();
	if (!ai)
		return;
	// Engineers / infiltrators / garrisonable buildings enter when appropriate; combat units attack
	ContainModuleInterface *tcm = target->getContainFor(attacker, TRUE);
	if (attacker->isKindOf(KINDOF_INFANTRY) && tcm
	    && (RA3OpenContain::isEngineerContain(tcm) || tcm->isGarrisonable())
	    && tcm->isValidContainerFor(attacker, TRUE)
	    && attacker->getRelationship(target) != ENEMIES)
	{
		ai->aiEnter(target, CMD_FROM_SCRIPT);
		return;
	}
	if (attacker->getTemplate())
	{
		const std::string norm = RA3Tutorial::normalizeName(attacker->getTemplate()->getName().str());
		if (norm.find("engineer") != std::string::npos && target->isKindOf(KINDOF_STRUCTURE))
		{
			ai->aiEnter(target, CMD_FROM_SCRIPT);
			return;
		}
	}
	ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

void executeCommandButtonOnUnit(Object *u, const AsciiString &cmdName, Object *targetObj, const Coord3D *targetPos = nullptr)
{
	if (!u || u->isEffectivelyDead() || cmdName.isEmpty())
		return;
	RA3UIData::Command rc;
	bool hasCmd = RA3UIData::command(cmdName.str(), rc);
	if (!hasCmd && _strnicmp(cmdName.str(), "RA3_", 4) == 0)
		hasCmd = RA3UIData::command(cmdName.str() + 4, rc);
	if (hasCmd)
	{
		if (rc.type == "EVACUATE")
		{
			if (ContainModuleInterface *cm = u->getContain())
				cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
			else if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiEvacuate(FALSE, CMD_FROM_SCRIPT);
			return;
		}
		if (rc.type == "SPECIAL_POWER" && !rc.power.empty())
		{
			if (const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(rc.power.c_str()))
			{
				if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, sp))
				{
					spm->setReadyFrame(0);
					if (targetObj)
						spm->doSpecialPowerAtObject(targetObj, 0);
					else if (targetPos)
						spm->doSpecialPowerAtLocation(targetPos, u->getOrientation(), 0);
					else if (rc.targetType == 0 || rc.targetType == 1)
						spm->doSpecialPowerAtLocation(u->getPosition(), u->getOrientation(), 0);
					else
						spm->doSpecialPower(0);
					return;
				}
			}
		}
		if (rc.type == "UNIT_BUILD" && !rc.object.empty())
		{
			const ThingTemplate *tt = resolveThingTemplate(rc.object.c_str());
			ProductionUpdateInterface *pu = u->getProductionUpdateInterface();
			if (tt && pu)
			{
				if (Player *owner = u->getControllingPlayer())
				{
					const Int cost = tt->calcCostToBuild(owner);
					if (static_cast<Int>(owner->getMoney()->countMoney()) < cost)
						owner->getMoney()->deposit(static_cast<UnsignedInt>(cost), FALSE);
				}
				pu->queueCreateUnit(tt, pu->requestUniqueUnitID());
				return;
			}
		}
		if ((rc.type == "OBJECT_UPGRADE" || rc.type == "PLAYER_UPGRADE") && !rc.upgrade.empty())
		{
			if (const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(rc.upgrade.c_str()))
			{
				if (RA3ProductionUpdate *pu = RA3ProductionUpdate::of(u))
					pu->queueRA3Upgrade(ut);
				else
					RA3ObjectExtension::giveUpgrade(u, ut);
				return;
			}
		}
	}
	// Fallback name matching if LogicCommand metadata wasn't found
	const std::string low = toLowerStr(cmdName.str());
	if (low.find("evacuate") != std::string::npos)
	{
		if (ContainModuleInterface *cm = u->getContain())
			cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
	}
}

Object *pickClosestAliveTeamMember(const Object *attacker, Team *targetTeam)
{
	if (!attacker || !targetTeam)
		return nullptr;
	Object *best = nullptr;
	Real bestD2 = 1.0e30f;
	const Coord3D *ap = attacker->getPosition();
	for (DLINK_ITERATOR<Object> iter = targetTeam->iterate_TeamMemberList(); !iter.done(); iter.advance())
	{
		Object *m = iter.cur();
		if (!m || m->isEffectivelyDead())
			continue;
		const Coord3D *mp = m->getPosition();
		const Real dx = mp->x - ap->x;
		const Real dy = mp->y - ap->y;
		const Real d2 = dx * dx + dy * dy;
		if (d2 < bestD2)
		{
			bestD2 = d2;
			best = m;
		}
	}
	return best;
}

void issueScriptAttackOnTeam(Object *attacker, const AsciiString &targetTeamName)
{
	if (!attacker || attacker->isEffectivelyDead() || targetTeamName.isEmpty())
		return;
	Team *targetTeam = resolveTeam(targetTeamName);
	if (!targetTeam)
		return;
	state().activeTeamAttacks[attacker->getID()] = targetTeamName;
	if (Object *victim = pickClosestAliveTeamMember(attacker, targetTeam))
		if (AIUpdateInterface *ai = attacker->getAIUpdateInterface())
			ai->aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

void updateActiveTeamAttacks()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	if (st.activeTeamAttacks.empty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < st.nextTeamAttackUpdateFrame)
		return;
	st.nextTeamAttackUpdateFrame = now + 8;

	for (auto it = st.activeTeamAttacks.begin(); it != st.activeTeamAttacks.end();)
	{
		Object *attacker = TheGameLogic->findObjectByID(it->first);
		Team *targetTeam = attacker && !attacker->isEffectivelyDead() ? resolveTeam(it->second) : nullptr;
		Object *victim = targetTeam ? pickClosestAliveTeamMember(attacker, targetTeam) : nullptr;
		if (!attacker || attacker->isEffectivelyDead() || !targetTeam || !victim)
		{
			it = st.activeTeamAttacks.erase(it);
			continue;
		}
		if (AIUpdateInterface *ai = attacker->getAIUpdateInterface())
		{
			Object *curGoal = ai->getGoalObject();
			if (!curGoal || curGoal->isEffectivelyDead() || curGoal->getTeam() != targetTeam || ai->isIdle())
				ai->aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		++it;
	}
}

Bool isCoOpCombatUnit(const Object *obj)
{
	if (!obj || obj->isEffectivelyDead() || !obj->getTemplate())
		return FALSE;
	if (obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_HARVESTER) || obj->isKindOf(KINDOF_IGNORES_SELECT_ALL))
		return FALSE;
	if (obj->getContainedBy() != nullptr || !obj->getAIUpdateInterface())
		return FALSE;
	const std::string norm = RA3Tutorial::normalizeName(obj->getTemplate()->getName().str());
	if (norm.find("miner") != std::string::npos || norm.find("mcv") != std::string::npos
	    || norm.find("spellbook") != std::string::npos || norm.find("engineer") != std::string::npos)
		return FALSE;
	return TRUE;
}

Player *findCoOpAllyAIPlayer()
{
	if (!ThePlayerList)
		return nullptr;
	Player *local = ThePlayerList->getLocalPlayer();
	MapScriptState &st = state();
	for (Int pIdx : st.aiMakeBasePlayers)
	{
		Player *p = ThePlayerList->getNthPlayer(pIdx);
		if (p && p != local && p->getPlayerType() == PLAYER_COMPUTER)
		{
			if (!local || !p->getDefaultTeam() || local->getRelationship(p->getDefaultTeam()) == ALLIES)
				return p;
		}
	}
	if (Player *p2 = resolvePlayer(AsciiString("Player_2")))
		if (p2 != local && p2->getPlayerType() == PLAYER_COMPUTER
			&& (!coopNoStandInOn() || !local || !p2->getDefaultTeam() || local->getRelationship(p2->getDefaultTeam()) == ALLIES))
			return p2;
	return nullptr;
}

Object *findNearestEnemyNearPosition(Player *allyAI, const Coord3D &center, Real maxRadius, Bool preferStructures)
{
	if (!allyAI || !TheGameLogic)
		return nullptr;
	Object *best = nullptr;
	Real bestScore = maxRadius * maxRadius;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj || obj->isEffectivelyDead() || obj->isKindOf(KINDOF_INERT))
			continue;
		if (allyAI->getRelationship(obj->getTeam()) != ENEMIES)
			continue;
		if (!obj->getBodyModule() || obj->getBodyModule()->isIndestructible())
			continue;
		const Coord3D *p = obj->getPosition();
		const Real dx = p->x - center.x;
		const Real dy = p->y - center.y;
		Real d2 = dx * dx + dy * dy;
		if (d2 > maxRadius * maxRadius)
			continue;
		if (preferStructures && obj->isKindOf(KINDOF_STRUCTURE))
			d2 *= 0.25f;
		if (d2 < bestScore)
		{
			bestScore = d2;
			best = obj;
		}
	}
	return best;
}

Bool buildingHasCommandForUnit(Object *builder, const ThingTemplate *unitTmpl)
{
	if (!builder || !unitTmpl)
		return FALSE;
	if (TheRA3LogicCommandSetStore)
	{
		if (const RA3LogicCommandSet *ra3Cs = TheRA3LogicCommandSetStore->findForObject(builder))
		{
			if (ra3Cs->hasBuildCommandFor(unitTmpl))
				return TRUE;
		}
	}
	if (TheControlBar)
	{
		if (const CommandSet *cs = TheControlBar->findCommandSet(builder->getCommandSetString()))
		{
			for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
			{
				const CommandButton *cb = cs->getCommandButton(i);
				if (cb && (cb->getCommandType() == GUI_COMMAND_UNIT_BUILD || cb->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT)
				    && cb->getThingTemplate() && cb->getThingTemplate()->isEquivalentTo(unitTmpl))
					return TRUE;
			}
		}
	}
	const std::string bNorm = RA3Tutorial::normalizeName(builder->getTemplate()->getName().str());
	if (unitTmpl->isKindOf(KINDOF_AIRCRAFT))
		return (builder->isKindOf(KINDOF_FS_AIRFIELD) || bNorm.find("airfield") != std::string::npos) ? TRUE : FALSE;
	if (unitTmpl->isKindOf(KINDOF_VEHICLE))
		return (RA3GameObjectTemplate::isNamedKindOf(builder->getTemplate(), "FS_WAR_FACTORY") || bNorm.find("warfactory") != std::string::npos) ? TRUE : FALSE;
	if (unitTmpl->isKindOf(KINDOF_INFANTRY))
		return (builder->isKindOf(KINDOF_FS_BARRACKS) || bNorm.find("barracks") != std::string::npos) ? TRUE : FALSE;
	return FALSE;
}

void queueCoOpAIProductionForNewlyAllowedUnit(Player *aiPlayer, const ThingTemplate *unitTmpl)
{
	if (!aiPlayer || !unitTmpl || !TheGameLogic || unitTmpl->isKindOf(KINDOF_STRUCTURE))
		return;
	const std::string norm = RA3Tutorial::normalizeName(unitTmpl->getName().str());
	if (norm.find("miner") != std::string::npos || norm.find("mcv") != std::string::npos
	    || norm.find("engineer") != std::string::npos)
		return;

	MapScriptState &st = state();
	st.coopAllowedUnit = unitTmpl;
	aiPlayer->setCanBuildUnits(TRUE);

	// (only when no RA3AIPlayer plays it: that one builds with its own budget and states)
	if (RA3AI::mapAIOn() && RA3AIPlayer::of(aiPlayer) != nullptr)
		return;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != aiPlayer || !obj->isKindOf(KINDOF_STRUCTURE))
			continue;
		ProductionUpdateInterface *pu = obj->getProductionUpdateInterface();
		if (!pu || !buildingHasCommandForUnit(obj, unitTmpl))
			continue;
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_DISABLED, FALSE);
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNPOWERED, FALSE);
		// Ensure Co-Commander has credits to build the scripted strike force
		if (aiPlayer->getMoney()->countMoney() < 25000)
			aiPlayer->getMoney()->deposit(25000, FALSE);
		Int queuedAny = 0;
		while (pu->getProductionCount() < 4)
		{
			if (!pu->queueCreateUnit(unitTmpl, pu->requestUniqueUnitID()))
				break;
			++queuedAny;
		}
		if (queuedAny == 0 && pu->getProductionCount() == 0 && TheThingFactory)
		{
			const UnsignedInt now = TheGameLogic->getFrame();
			if (now >= st.nextCoOpFallbackSpawnFrame && aiPlayer->getDefaultTeam())
			{
				st.nextCoOpFallbackSpawnFrame = now + 45;
				if (Object *spawned = TheThingFactory->newObject(unitTmpl, aiPlayer->getDefaultTeam()))
				{
					if (RA3ObjectExtension::purchasePriceOn())
						RA3ObjectExtension::setPurchasePrice(spawned, (Real)unitTmpl->calcCostToBuild(aiPlayer));
					Coord3D spawnPos = *obj->getPosition();
					const Real ang = obj->getOrientation();
					spawnPos.x += 75.0f * Cos(ang);
					spawnPos.y += 75.0f * Sin(ang);
					if (TheTerrainLogic)
						spawnPos.z = TheTerrainLogic->getGroundHeight(spawnPos.x, spawnPos.y);
					spawned->setPosition(&spawnPos);
					spawned->setOrientation(ang);
					aiPlayer->onUnitCreated(obj, spawned);
				}
			}
		}
		break;
	}
}

void dispatchCoOpAIUnitsNow(Bool forceReissue)
{
	if (!TheGameLogic || (coopNoStandInOn() && RA3AI::mapAIOn()))
		return;
	MapScriptState &st = state();
	Player *allyAI = findCoOpAllyAIPlayer();
	if (!allyAI)
		return;
	// (an RA3AIPlayer does it by its own states: strategic directives and beacons)
	if (RA3AI::mapAIOn() && RA3AIPlayer::of(allyAI) != nullptr)
		return;

	// Check if a tutorial hotspot is active and grab its linked world coordinate
	if (!st.coopHotSpotActive && RA3Tutorial::isActive())
	{
		for (const RA3Tutorial::HotSpot &hs : RA3Tutorial::state().hotSpots)
		{
			if (hs.active && hs.hasPos)
			{
				st.coopHotSpotActive = TRUE;
				st.coopHotSpotPos = hs.pos;
				forceReissue = TRUE;
				break;
			}
		}
	}

	// Keep Co-Commander strike force topped up during active assault / hotspot objectives
	if (st.coopAllowedUnit && (st.coopHotSpotActive || st.coopOrder == "assault"))
	{
		Int haveOrQueued = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != allyAI)
				continue;
			if (obj->getTemplate() && obj->getTemplate()->isEquivalentTo(st.coopAllowedUnit))
				++haveOrQueued;
			if (ProductionUpdateInterface *pu = obj->getProductionUpdateInterface())
				haveOrQueued += static_cast<Int>(pu->countUnitTypeInQueue(st.coopAllowedUnit));
		}
		if (haveOrQueued < 4)
			queueCoOpAIProductionForNewlyAllowedUnit(allyAI, st.coopAllowedUnit);
	}

	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != allyAI || !isCoOpCombatUnit(obj))
			continue;
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (!ai)
			continue;

		const Coord3D *goalPos = nullptr;
		if (st.coopHotSpotActive && obj->isKindOf(KINDOF_AIRCRAFT))
			goalPos = &st.coopHotSpotPos;
		else if ((st.coopOrder == "holdPosition" || st.coopOrder == "assault" || st.coopOrder == "holdObject") && st.coopHasPos)
			goalPos = &st.coopOrderPos;
		else if (st.coopHotSpotActive)
			goalPos = &st.coopHotSpotPos;

		Bool driftedFromOrder = FALSE;
		if (goalPos && (!ai->getGoalObject() || ai->getGoalObject()->isEffectivelyDead()))
		{
			const Real dx = obj->getPosition()->x - goalPos->x;
			const Real dy = obj->getPosition()->y - goalPos->y;
			if (dx * dx + dy * dy > 320.0f * 320.0f)
				driftedFromOrder = TRUE;
		}
		if (!forceReissue && !ai->isIdle() && !driftedFromOrder)
			continue;

		if (st.coopHotSpotActive && obj->isKindOf(KINDOF_AIRCRAFT))
		{
			if (Object *enemy = findNearestEnemyNearPosition(allyAI, st.coopHotSpotPos, 750.0f, TRUE))
				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else
				ai->aiAttackMoveToPosition(&st.coopHotSpotPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			continue;
		}

		if (st.coopOrder == "holdObject")
		{
			Object *target = (st.coopOrderTargetID != INVALID_ID) ? TheGameLogic->findObjectByID(st.coopOrderTargetID) : nullptr;
			if (target && !target->isEffectivelyDead())
				ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else if (st.coopHasPos)
				ai->aiAttackMoveToPosition(&st.coopOrderPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		else if ((st.coopOrder == "holdPosition" || st.coopOrder == "assault") && st.coopHasPos)
		{
			if (Object *enemy = findNearestEnemyNearPosition(allyAI, st.coopOrderPos, 800.0f, FALSE))
				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else
				ai->aiAttackMoveToPosition(&st.coopOrderPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		else if (st.coopHotSpotActive)
		{
			if (Object *enemy = findNearestEnemyNearPosition(allyAI, st.coopHotSpotPos, 750.0f, TRUE))
				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
	}
}

void updateCoOpAI()
{
	if (!TheGameLogic || (coopNoStandInOn() && RA3AI::mapAIOn()))
		return;
	MapScriptState &st = state();
	if (st.aiMakeBasePlayers.empty() && st.coopOrder.empty() && !st.coopHotSpotActive)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < st.nextCoOpDispatchFrame)
		return;
	st.nextCoOpDispatchFrame = now + LOGICFRAMES_PER_SECOND;
	dispatchCoOpAIUnitsNow(FALSE);
}

/// GGC_RA3_SCRIPT_TRANSFER_OLD=1
void playerTransferAsBefore(Player *from, Player *to)
{
	if (TheRA3UpgradeCenter)
		for (const RA3UpgradeTemplate *upgrade : TheRA3UpgradeCenter->getAllUpgrades())
			if (upgrade && upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && RA3Player::of(from)->hasRA3UpgradeComplete(upgrade))
				RA3Player::of(to)->addRA3Upgrade(upgrade, RA3_UPGRADE_STATUS_COMPLETE);
	{
		const ScriptMoney notAnIncome;
		const UnsignedInt money = from->getMoney()->countMoney();
		from->getMoney()->withdraw(money, FALSE);
		to->getMoney()->deposit(money, FALSE);
	}
	std::vector<Object *> things;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->getControllingPlayer() == from && obj->getID() != RA3Player::of(from)->getRA3SpellBook() && !obj->isKindOf(KINDOF_INERT)
			&& !objectMatchesKindOfName(obj, "IGNORED_IN_GUI") && !objectMatchesKindOfName(obj, "MOVE_ONLY"))
			things.push_back(obj);
	for (Object *obj : things)
	{
		if (TheInGameUI && obj->getDrawable() && obj->getDrawable()->isSelected() && !to->isLocalPlayer())
			TheInGameUI->deselectDrawable(obj->getDrawable());
		obj->setTeam(to->getDefaultTeam());
		refreshObjectTeamAppearance(obj);
	}
}

/// what the order to hunt came to (RA3AIUpdateInterface::privateHunt): the nearest of what its computer's enemies have is attacked
void huntAsBefore(Object *unit)
{
	AIUpdateInterface *ai = unit != nullptr ? unit->getAIUpdateInterface() : nullptr;
	if (ai == nullptr || !unit->isMobile() || unit->isKindOf(KINDOF_PROJECTILE))
		return;
	const RA3AIPlayer *computer = RA3AIPlayer::of(unit->getControllingPlayer());
	if (Object *target = computer != nullptr ? computer->nearestHunted(unit) : nullptr)
		ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// an action by the older switches; one nobody knows does nothing
ActiveSeqRun::WaitKind executeOldAction(const RA3ScriptAction *a, Coord3D *outWaitGoal)
{
	MapScriptState &st = state();
	const AsciiString &sym = a->getRA3Name();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	auto collectActionTeamMembers = [&](const AsciiString &tName, std::vector<Object *> &members, Team **outTeam = nullptr) -> Bool
	{
		members.clear();
		Team *t = resolveTeam(tName);
		if (outTeam)
			*outTeam = t;
		if (t)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (!m->isEffectivelyDead())
						members.push_back(m);
			return TRUE;
		}
		if (RA3AI::campaignSkirmishAINew())
			return RA3AIPlayer::collectAITeamMembers(tName.str(), members);
		return FALSE;
	};

	if (sym == "DEFEAT")
	{
		st.scriptResult = "defeat";
		if (st.pendingExitFrame == 0)
			st.pendingExitFrame = now + 45;
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_SHOW_INFOBOX")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		RA3Tutorial::showInfoBox(unitName.str(), u ? u->getID() : INVALID_ID,
		                         u ? u->getPosition() : nullptr,
		                         actStr(a, 1).str(), actReal(a, 2, 0.0f), actStr(a, 3).str());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_REMOVE_INFOBOX")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		RA3Tutorial::removeInfoBox(unitName.str(), u ? u->getID() : INVALID_ID);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_UI_UNIT_ABILITY_BUTTON")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		const char *slash = strchr(unitName.str(), '/');
		const char *cleanName = (slash && slash[1] != '\0') ? (slash + 1) : unitName.str();
		RA3Tutorial::setFlashAbilityButton(cleanName, u ? u->getID() : INVALID_ID, actStr(a, 1).str(), actBool(a, 2) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_UI_UNIT_ABILITY_BUTTON")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		const char *slash = strchr(unitName.str(), '/');
		const char *cleanName = (slash && slash[1] != '\0') ? (slash + 1) : unitName.str();
		RA3Tutorial::setDisableAbilityButton(cleanName, u ? u->getID() : INVALID_ID, actStr(a, 1).str(), actBool(a, 2) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LINK_MISSION_OBJECTIVE_TO_OBJECT")
	{
		const AsciiString &objId = actStr(a, 0);
		if (!actBool(a, 2, TRUE))
		{
			RA3Tutorial::unlinkObjective(objId.str());
		}
		else
		{
			Object *u = resolveUnit(actStr(a, 1));
			if (u)
				RA3Tutorial::linkObjectiveObject(objId.str(), u->getID());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LINK_MISSION_OBJECTIVE_TO_WAYPOINT")
	{
		const AsciiString &objId = actStr(a, 0);
		if (!actBool(a, 2, TRUE))
		{
			RA3Tutorial::unlinkObjective(objId.str());
		}
		else if (TheTerrainLogic)
		{
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
				RA3Tutorial::linkObjectivePosition(objId.str(), *wp->getLocation());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LINK_MISSION_HOT_SPOT_TO_WAYPOINT")
	{
		if (actBool(a, 2, TRUE) && TheTerrainLogic)
		{
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
				RA3Tutorial::linkHotSpotPosition(actStr(a, 0).str(), *wp->getLocation());
		}
		else if (!actBool(a, 2, TRUE) && campaignScriptsP5On())
		{
			RA3Tutorial::unlinkHotSpot(actStr(a, 0).str());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_MISSION_HOT_SPOT_VISIBILITY")
	{
		RA3Tutorial::setHotSpotVisible(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "RADAR_CREATE_EVENT")
	{
		if (TheRadar && a->getNumParameters() >= 1 && a->getParameter(0))
		{
			Coord3D loc = {0.0f, 0.0f, 0.0f};
			a->getParameter(0)->getCoord3D(&loc);
			TheRadar->createEvent(&loc, mapRA3RadarEventType(actInt(a, 1, 0)));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "OBJECT_CREATE_RADAR_EVENT")
	{
		if (TheRadar)
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				TheRadar->createEvent(u->getPosition(), mapRA3RadarEventType(actInt(a, 1, 0)));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVE_CAMERA_TO")
	{
		if (TheTacticalView)
		{
			const AsciiString &targetName = actStr(a, 0);
			const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
			const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
			const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
			const Real easeInMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
			const Real easeOutMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
			if (const NamedCamera *nc = findNamedCamera(targetName))
			{
				if (ms <= 50)
				{
					TheTacticalView->lookAt(&nc->lookAt);
					TheTacticalView->setAngle(nc->zoom);
					if (nc->pitch > 0.0f)
						TheTacticalView->setZoom(nc->pitch);
				}
				else
				{
					TheTacticalView->moveCameraTo(&nc->lookAt, ms, shutterMs, FALSE, easeInMs, easeOutMs);
					Coord3D lookDirPt;
					lookDirPt.x = nc->lookAt.x - std::sin(nc->zoom) * 100000.0f;
					lookDirPt.y = nc->lookAt.y + std::cos(nc->zoom) * 100000.0f;
					lookDirPt.z = 0.0f;
					TheTacticalView->cameraModLookToward(&lookDirPt);
					if (nc->pitch > 0.0f)
						TheTacticalView->zoomCamera(nc->pitch, ms, easeInMs, easeOutMs);
				}
			}
			else if (TheTerrainLogic)
			{
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(targetName))
				{
					if (ms <= 50)
						TheTacticalView->lookAt(wp->getLocation());
					else
						TheTacticalView->moveCameraTo(wp->getLocation(), ms, shutterMs, FALSE, easeInMs, easeOutMs);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVE_CAMERA_TO_NAMED")
	{
		if (TheTacticalView)
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Coord3D loc = effectiveObjectPosition(u);
				const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
				const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
				const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
				const Real easeInMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
				const Real easeOutMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
				if (ms <= 50)
					TheTacticalView->lookAt(&loc);
				else
					TheTacticalView->moveCameraTo(&loc, ms, shutterMs, FALSE, easeInMs, easeOutMs);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ZOOM_CAMERA")
	{
		if (TheTacticalView)
		{
			const Real zoom = actReal(a, 0, 1.0f);
			const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
			const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
			const Real easeInMs = std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f;
			const Real easeOutMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
			if (ms <= 50)
				TheTacticalView->setZoom(zoom);
			else
				TheTacticalView->zoomCamera(zoom, ms, easeInMs, easeOutMs);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_INPUT")
	{
		RA3Tutorial::setInputDisabled(true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ENABLE_INPUT")
	{
		RA3Tutorial::setInputDisabled(false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_REVEAL_PERMANENTLY_AT_WAYPOINT")
	{
		if (ThePartitionManager && TheTerrainLogic)
		{
			Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 0));
			const Real radius = actReal(a, 1, 200.0f);
			std::vector<Player *> targets;
			resolveTargetPlayers(actStr(a, 2), targets);
			PlayerMaskType mask = 0;
			for (Player *p : targets)
				mask |= p->getPlayerMask();
			if (wp && mask != 0 && radius > 0.0f)
			{
				const std::string key = toLowerStr(actStr(a, 3).str());
				auto prev = st.namedReveals.find(key);
				if (prev != st.namedReveals.end())
				{
					ThePartitionManager->undoShroudReveal(prev->second.x, prev->second.y, prev->second.radius, prev->second.playerMask);
					st.namedReveals.erase(prev);
				}
				NamedShroudReveal rev;
				rev.x = wp->getLocation()->x;
				rev.y = wp->getLocation()->y;
				rev.radius = radius;
				rev.playerMask = mask;
				ThePartitionManager->doShroudReveal(rev.x, rev.y, rev.radius, rev.playerMask);
				if (!key.empty())
					st.namedReveals[key] = rev;
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CREATE_UNNAMED_ON_TEAM_AT_WAYPOINT_WITH_ORIENTATION")
	{
		if (TheThingFactory && TheTerrainLogic)
		{
			const ThingTemplate *tmpl = resolveThingTemplate(actStr(a, 0).str());
			Team *team = resolveTeam(actStr(a, 1));
			if (!team && ThePlayerList && ThePlayerList->getLocalPlayer())
				team = ThePlayerList->getLocalPlayer()->getDefaultTeam();
			Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 2));
			const Real angle = actReal(a, 3, 0.0f);
			if (tmpl && team && wp)
			{
				Object *obj = TheThingFactory->newObject(tmpl, team);
				if (obj)
				{
					if (RA3ObjectExtension::purchasePriceOn() && obj->getControllingPlayer())
						RA3ObjectExtension::setPurchasePrice(obj, (Real)tmpl->calcCostToBuild(obj->getControllingPlayer()));
					Coord3D pos = *wp->getLocation();
					pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					obj->setPosition(&pos);
					obj->setOrientation(angle);
					obj->setProducer(nullptr);
					if (Player *owner = obj->getControllingPlayer())
					{
						if (obj->isKindOf(KINDOF_STRUCTURE))
						{
							if (!RA3Player::footprintWhenBuilt())
								TheAI->pathfinder()->addObjectToPathfindMap(obj);
							owner->onStructureCreated(nullptr, obj);
							owner->onStructureConstructionComplete(nullptr, obj, FALSE);
						}
						else
						{
							owner->onUnitCreated(nullptr, obj);
						}
					}
					notifyObjectReady(obj);	// (Uprising 0x5A1750's 75B950)
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_REF_TO_NEREST_TEAM_OF_TYPE_OWNED_BY_PLAYER")
	{
		const AsciiString &typeOrList = actStr(a, 0);
		Player *owner = resolvePlayer(actStr(a, 1));
		Team *nearTeam = resolveTeam(actStr(a, 2));
		const AsciiString &refName = actStr(a, 3);
		if (owner && refName.isNotEmpty() && TheGameLogic)
		{
			bool hasAnchor = false;
			Coord3D anchor = {0.0f, 0.0f, 0.0f};
			if (nearTeam)
			{
				Int n = 0;
				for (DLINK_ITERATOR<Object> iter = nearTeam->iterate_TeamMemberList(); !iter.done(); iter.advance())
				{
					Object *m = iter.cur();
					if (m && !m->isEffectivelyDead())
					{
						anchor.x += m->getPosition()->x;
						anchor.y += m->getPosition()->y;
						++n;
					}
				}
				if (n > 0)
				{
					anchor.x /= static_cast<Real>(n);
					anchor.y /= static_cast<Real>(n);
					hasAnchor = true;
				}
			}

			Object *best = nullptr;
			Real bestD2 = 1e30f;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != owner)
					continue;
				if (!objectMatchesTypeOrList(obj, typeOrList))
					continue;
				if (!hasAnchor)
				{
					best = obj;
					break;
				}
				const Real dx = obj->getPosition()->x - anchor.x;
				const Real dy = obj->getPosition()->y - anchor.y;
				const Real d2 = dx * dx + dy * dy;
				if (d2 < bestD2)
				{
					bestD2 = d2;
					best = obj;
				}
			}
			if (best)
			{
				st.unitRefs[normalizeScriptKey(refName)] = best->getID();
				if (best->getName().isEmpty())
					transferObjectName(refName, best);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SELECT_OBJECT")
	{
		const ScriptSelects free(st.selectionLocked);
		Player *p = resolvePlayer(actStr(a, 0));
		Object *u = resolveUnit(actStr(a, 1));
		if (u && !u->isEffectivelyDead())
		{
			if (!p || p->isLocalPlayer())
			{
				if (TheInGameUI)
				{
					TheInGameUI->deselectAllDrawables();
					if (Drawable *d = u->getDrawable())
						TheInGameUI->selectDrawable(d);
				}
			}
			if (RA3GroupOrders::withoutGroups() && RA3Player::of(p))
				RA3Player::of(p)->selectOnly(u);
			else if (p && TheAI)
			{
				AIGroupPtr grp = TheAI->createGroup();
				if (grp)
				{
					grp->add(u);
#if RETAIL_COMPATIBLE_AIGROUP
					p->setCurrentlySelectedAIGroup(grp);
					TheAI->destroyGroup(grp);
#else
					p->setCurrentlySelectedAIGroup(grp.Peek());
#endif
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_DELETE")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (Object *container = u->getContainedBy())
				if (ContainModuleInterface *cm = container->getContain())
					cm->removeFromContain(u, TRUE);
			TheGameLogic->destroyObject(u);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_DELETE")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
			{
				if (Object *container = m->getContainedBy())
					if (ContainModuleInterface *cm = container->getContain())
						cm->removeFromContain(m, TRUE);
				TheGameLogic->destroyObject(m);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_TELEPORT_TO_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			if (Object *container = u->getContainedBy())
				if (ContainModuleInterface *cm = container->getContain())
					cm->removeFromContain(u, TRUE);
			Coord3D pos = *wp->getLocation();
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiIdle(CMD_FROM_SCRIPT);
			u->setPosition(&pos);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_HEALTH")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (BodyModuleInterface *body = u->getBodyModule())
			{
				const Real pct = std::max(0.0f, std::min(100.0f, actReal(a, 1, 100.0f)));
				const Real desired = std::max(1.0f, body->getMaxHealth() * (pct / 100.0f));
				body->internalChangeHealth(desired - body->getHealth());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_TEAM")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Team *t = resolveTeam(actStr(a, 1));
		if (u && t)
			transferObjectTeamPreservingScriptMove(u, t);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_TRANSFER_OWNERSHIP_PLAYER")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Player *p = resolvePlayer(actStr(a, 1));
		if (u && p && p->getDefaultTeam())
			transferObjectTeamPreservingScriptMove(u, p->getDefaultTeam());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_TRANSFER_TO_PLAYER")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Player *p = resolvePlayer(actStr(a, 1));
		if (t && p && p->getDefaultTeam())
		{
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
				transferObjectTeamPreservingScriptMove(m, p->getDefaultTeam());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_TRANSFER_OWNERSHIP_PLAYER")
	{
		Player *srcPlayer = resolvePlayer(actStr(a, 0));
		Player *dstPlayer = resolvePlayer(actStr(a, 1));
		if (srcPlayer && dstPlayer && srcPlayer != dstPlayer)
		{
			// Preserve per-player RA3SpellBook while transferring units and buildings
			const ObjectID srcSpellBook = RA3Player::of(srcPlayer)->getRA3SpellBook();
			if (dstPlayer->getDefaultTeam() && TheGameLogic)
			{
				std::vector<Object *> toTransfer;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getID() == srcSpellBook)
						continue;
					if (obj->getControllingPlayer() == srcPlayer)
						toTransfer.push_back(obj);
				}
				for (Object *obj : toTransfer)
				{
					if (TheInGameUI && obj->getDrawable() && obj->getDrawable()->isSelected() && !dstPlayer->isLocalPlayer())
						TheInGameUI->deselectDrawable(obj->getDrawable());
					obj->setTeam(dstPlayer->getDefaultTeam());
					refreshObjectTeamAppearance(obj);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVE_TEAM_TO")
	{
		std::vector<Object *> members;
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (wp && collectActionTeamMembers(actStr(a, 0), members))
		{
			for (Object *m : members)
			{
				st.activeTeamAttacks.erase(m->getID());
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
				{
					applyReverseMoveIfArmed(m);
					st.lastScriptMoveGoals[m->getID()] = std::make_pair(*wp->getLocation(), now);
					ai->aiMoveToPosition(wp->getLocation(), CMD_FROM_SCRIPT);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ATTACK_MOVE_TEAM_TO")
	{
		std::vector<Object *> members;
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (wp && collectActionTeamMembers(actStr(a, 0), members))
		{
			for (Object *m : members)
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					ai->aiAttackMoveToPosition(wp->getLocation(), NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FOLLOW_WAYPOINTS")
	{
		Team *t = resolveTeam(actStr(a, 0));
		const AsciiString &pathLabel = actStr(a, 1);
		const Bool asTeam = actBool(a, 2, FALSE);
		if (t && pathLabel.isNotEmpty() && TheTerrainLogic)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
			{
				Object *m = iter.cur();
				AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr;
				if (!ai)
					continue;
				Waypoint *wp = TheTerrainLogic->getClosestWaypointOnPath(m->getPosition(), pathLabel);
				if (!wp)
					wp = findFinalWaypointOfPath(pathLabel, m->getPosition());
				if (wp)
				{
					if (asTeam)
						ai->aiFollowWaypointPathAsTeam(wp, CMD_FROM_SCRIPT);
					else
						ai->aiFollowWaypointPath(wp, CMD_FROM_SCRIPT);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_STOP")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
				{
					st.activeTeamAttacks.erase(m->getID());
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiIdle(CMD_FROM_SCRIPT);
				}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FACE_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (u && target)
		{
			const Coord3D dst = effectiveObjectPosition(target);
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiFacePosition(&dst, CMD_FROM_SCRIPT);
			else
				u->setOrientation(std::atan2(dst.y - u->getPosition()->y, dst.x - u->getPosition()->x));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FACE_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			st.activeTeamAttacks.erase(u->getID());
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiFacePosition(wp->getLocation(), CMD_FROM_SCRIPT);
			else
				u->setOrientation(std::atan2(wp->getLocation()->y - u->getPosition()->y, wp->getLocation()->x - u->getPosition()->x));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_ATTACK_TEAM")
	{
		issueScriptAttackOnTeam(resolveUnit(actStr(a, 0)), actStr(a, 1));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_ATTACK_NAMED")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_ATTACK_TEAM")
	{
		Team *t = resolveTeam(actStr(a, 0));
		const AsciiString &targetTeamName = actStr(a, 1);
		if (t && targetTeamName.isNotEmpty())
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					issueScriptAttackOnTeam(m, targetTeamName);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_CONTEXT_SENSITIVE_ATTACK")
	{
		contextSensitiveAttackUnit(resolveUnit(actStr(a, 0)), resolveUnit(actStr(a, 1)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_CONTEXT_SENSITIVE_ATTACK")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				contextSensitiveAttackUnit(iter.cur(), target);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_GARRISON_SPECIFIC_BUILDING")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *bldg = resolveUnit(actStr(a, 1));
		if (u && bldg)
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiEnter(bldg, CMD_FROM_SCRIPT);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_GARRISON_SPECIFIC_BUILDING_INSTANTLY")
	{
		instantContainObject(resolveUnit(actStr(a, 0)), resolveUnit(actStr(a, 1)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_GARRISON_SPECIFIC_BUILDING")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *bldg = resolveUnit(actStr(a, 1));
		if (t && bldg)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiEnter(bldg, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_GARRISON_SPECIFIC_BUILDING_INSTANTLY")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *container = resolveUnit(actStr(a, 1));
		if (t && container)
		{
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
				instantContainObject(m, container);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_USE_COMMANDBUTTON_ABILITY")
	{
		Object *u = resolveUnit(actStr(a, 0));
		executeCommandButtonOnUnit(u, actStr(a, 1), nullptr);
		return (u && outWaitGoal) ? ActiveSeqRun::WAIT_ABILITY_FINISH : ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_USE_COMMANDBUTTON_ABILITY_ON_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		executeCommandButtonOnUnit(u, actStr(a, 1), resolveUnit(actStr(a, 2)));
		return (u && outWaitGoal) ? ActiveSeqRun::WAIT_ABILITY_FINISH : ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_USE_COMMANDBUTTON_ABILITY")
	{
		Team *t = resolveTeam(actStr(a, 0));
		if (t)
		{
			const AsciiString &cmd = actStr(a, 1);
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
				executeCommandButtonOnUnit(m, cmd, nullptr);
		}
		return (t && outWaitGoal) ? ActiveSeqRun::WAIT_ABILITY_FINISH : ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_STANCE")
	{
		setStanceOnObject(resolveUnit(actStr(a, 0)), actInt(a, 1, 0));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_SET_STANCE")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const Int stance = actInt(a, 1, 0);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				setStanceOnObject(iter.cur(), stance);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FLASH")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			const Int sec = actInt(a, 1, 0);
			if (sec > 0)
			{
				st.scriptFlashUntil[u->getID()] = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
				if (Drawable *d = u->getDrawable())
					d->flashAsSelected();
			}
			else
			{
				st.scriptFlashUntil.erase(u->getID());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FLASH")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const Int sec = actInt(a, 1, 0);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
			{
				if (Object *m = iter.cur())
				{
					if (sec > 0)
					{
						st.scriptFlashUntil[m->getID()] = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
						if (Drawable *d = m->getDrawable())
							d->flashAsSelected();
					}
					else
					{
						st.scriptFlashUntil.erase(m->getID());
					}
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_OUTLINE")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			const AsciiString &mode = actStr(a, 1);
			// Match RA3Render::OutlineBits (0x40 = OUTLINE_SELECTED, 0x80 = OUTLINE_HOVER, 0xC0 = OUTLINE_ATTACK)
			unsigned mark = 0;
			if (mode.compareNoCase("HOVER_ATTACK") == 0 || mode.compareNoCase("ATTACK") == 0)
				mark = 0xC0u;
			else if (mode.compareNoCase("SELECTED") == 0)
				mark = 0x40u;
			else if (mode.compareNoCase("HOVER_SELECT") == 0 || mode.compareNoCase("HOVER") == 0)
				mark = 0x80u;
			if (mark != 0)
			{
				st.scriptOutlines[u->getID()] = mark;
				if (Drawable *d = u->getDrawable())
					d->flashAsSelected();
			}
			else
			{
				st.scriptOutlines.erase(u->getID());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ALLOW_DISALLOW_ONE_BUILDING")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const AsciiString &typeOrList = actStr(a, 1);
		const Bool allow = actBool(a, 2);

		std::vector<std::string> targets;
		if (isObjectListName(typeOrList))
		{
			auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
			if (lIt != st.objectLists.end())
				targets.assign(lIt->second.begin(), lIt->second.end());
		}
		else if (typeOrList.isNotEmpty())
		{
			targets.push_back(RA3Tutorial::normalizeName(typeOrList.str()));
		}

		for (Player *p : players)
		{
			std::set<std::string> &dis = st.disallowedBuildings[p->getPlayerIndex()];
			for (const std::string &tNorm : targets)
			{
				if (allow)
					dis.erase(tNorm);
				else
					dis.insert(tNorm);
			}
			if (allow && p->getPlayerType() == PLAYER_COMPUTER && targets.size() == 1)
			{
				if (const ThingTemplate *tt = resolveThingTemplate(typeOrList.str()))
					queueCoOpAIProductionForNewlyAllowedUnit(p, tt);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_MONEY")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int targetMoney = std::max(0, actInt(a, 1, 0));
		for (Player *p : players)
		{
			const Int cur = static_cast<Int>(p->getMoney()->countMoney());
			if (targetMoney > cur)
				p->getMoney()->deposit(static_cast<UnsignedInt>(targetMoney - cur), FALSE);
			else if (targetMoney < cur)
				p->getMoney()->withdraw(static_cast<UnsignedInt>(cur - targetMoney), FALSE);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_GIVE_MONEY")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int delta = actInt(a, 1, 0);
		for (Player *p : players)
		{
			if (delta > 0)
				p->getMoney()->deposit(static_cast<UnsignedInt>(delta), FALSE);
			else if (delta < 0)
				p->getMoney()->withdraw(static_cast<UnsignedInt>(-delta), FALSE);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_OVERRIDE_RELATION_TO_TEAM")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		Team *t = resolveTeam(actStr(a, 1));
		if (p && t && a->getNumParameters() >= 3)
			p->setTeamRelationship(t, parseScriptRelation(a->getParameter(2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_SET_OVERRIDE_RELATION_TO_TEAM")
	{
		Team *tA = resolveTeam(actStr(a, 0));
		Team *tB = resolveTeam(actStr(a, 1));
		if (tA && tB && a->getNumParameters() >= 3)
			tA->setOverrideTeamRelationship(tB->getID(), parseScriptRelation(a->getParameter(2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_MAX_PLAYER_POWER_POINTS")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int maxPts = std::max(0, actInt(a, 1, 0));
		for (Player *p : players)
		{
			st.maxPlayerPowerPoints[p->getPlayerIndex()] = maxPts;
			if (RA3Player::techManagerOf(p) && RA3Player::techManagerOf(p)->getTechPoints() > maxPts)
				RA3Player::techManagerOf(p)->setTechPoints(maxPts);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_PLAYER_POWER_POINTS")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int pts = std::max(0, actInt(a, 1, 0));
		for (Player *p : players)
		{
			RA3PlayerTechManager *tm = RA3Player::techManagerOf(p);
			if (!tm)
				continue;
			Int capped = pts;
			auto mIt = st.maxPlayerPowerPoints.find(p->getPlayerIndex());
			if (mIt != st.maxPlayerPowerPoints.end() && mIt->second >= 0 && capped > mIt->second)
				capped = mIt->second;
			if (capped > 0)
			{
				const Int maxRanks = std::max(1, tm->getMaxRankLevel());
				const Int wantRank = std::min(maxRanks, 1 + capped);
				if (tm->getRankLevel() < wantRank)
					tm->setRankLevel(wantRank);
			}
			tm->setTechPoints(capped);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_GRANT_SPECIAL_POWER")
	{
		const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 0).str());
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 1), players);
		if (sp)
		{
			for (Player *p : players)
			{
				if (sp->getRequiredPlayerTech() && RA3Player::techManagerOf(p))
					RA3Player::techManagerOf(p)->grantTech(sp->getRequiredPlayerTech());
				st.specialPowerAvail[p->getPlayerIndex()][RA3Tutorial::normalizeName(sp->getName().str())] = POWER_AVAIL_AVAILABLE;
				if (Object *book = TheGameLogic ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr)
					if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(book, sp))
						spm->setReadyFrame(0);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_FIRE_SPECIAL_POWER_AT_WAYPOINT")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
		if (p && sp && wp && TheGameLogic)
		{
			if (sp->getRequiredPlayerTech() && !RA3Player::of(p)->hasRA3Tech(sp->getRequiredPlayerTech()) && RA3Player::techManagerOf(p))
				RA3Player::techManagerOf(p)->grantTech(sp->getRequiredPlayerTech());
			Object *source = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook());
			RA3SpecialPowerModule *spm = source ? RA3ObjectExtension::specialPowerModule(source, sp) : nullptr;
			if (!spm)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != p)
						continue;
					if ((spm = RA3ObjectExtension::specialPowerModule(obj, sp)) != nullptr)
						break;
				}
			}
			if (spm)
			{
				Coord3D loc = *wp->getLocation();
				loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
				spm->setReadyFrame(0);
				spm->doSpecialPowerAtLocation(&loc, 0.0f, 0);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_AI_TRANSFER_ALL")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		const Bool rec = actBool(a, 1, TRUE);
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
				ra3ai->transferAll(rec, /*alsoStart=*/TRUE);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAY_SOUND_EFFECT")
	{
		const AsciiString &evName = actStr(a, 0);
		notifyAudioPlayed(evName);
		if (TheAudio && evName.isNotEmpty())
		{
			AudioEventRTS ev(evName);
			ev.setIsLogicalAudio(TRUE);
			if (ThePlayerList && ThePlayerList->getLocalPlayer())
				ev.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
			TheAudio->addAudioEvent(&ev);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "AUDIO_MAKE_SOUND_IMMUNE_TO_FADE")
	{
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "EVA_SET_ENABLED_DISABLED")
	{
		if (TheEva)
			TheEva->setEvaEnabled(actBool(a, 0));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PATH_MUSIC_PLAY_EVENT")
	{
		const AsciiString &ev = actStr(a, 0);
		if (ev.isNotEmpty())
		{
			RA3Music::event(ev.str());
			if (campaignScriptsP5On())
				RA3AudioSettings4::triggerPathMusicEvent(ev.str());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MUSIC_PLAY_TRACK_FINITE_TIMES")
	{
		const AsciiString &track = actStr(a, 0);
		if (TheAudio && track.isNotEmpty())
		{
			AudioEventRTS ev(track);
			TheAudio->addAudioEvent(&ev);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVIE_PLAY_RADAR")
	{
		RA3Tutorial::playRadarMovie(actStr(a, 0).str());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NO_OP")
		return ActiveSeqRun::WAIT_NONE;

	if (sym == "SET_FLAG")
	{
		st.flags[variableKey(actStr(a, 0))] = (actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_TIMER")
	{
		startTimer(actStr(a, 0), actInt(a, 1, 0), FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_MILLISECOND_TIMER")
	{
		startTimer(actStr(a, 0), secondsToFrames(actReal(a, 1, 0.0f)), TRUE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_COUNTER")
	{
		// 0x58AF90: a running timer goes on from the new value
		ScriptCounter &counter = st.counters[variableKey(actStr(a, 0))];
		counter.value = actInt(a, 1, 0);
		counter.seconds = FALSE;
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "COUNTER_MATH_COUNTER")
	{
		const Int op = actInt(a, 1, 0);
		const Int srcVal = counterValue(actStr(a, 2));
		Int &dstVal = st.counters[variableKey(actStr(a, 0))].value;
		switch (op)
		{
			case 0: dstVal += srcVal; break;
			case 1: dstVal -= srcVal; break;
			case 2: dstVal *= srcVal; break;
			case 3: if (srcVal != 0) dstVal /= srcVal; break;
			case 4: dstVal = srcVal; break;
			default: dstVal += srcVal; break;
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ENABLE_SCRIPT")
	{
		setScriptOrGroupEnabledAllSides(actStr(a, 0), true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_SCRIPT")
	{
		setScriptOrGroupEnabledAllSides(actStr(a, 0), false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_KILL")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (BodyModuleInterface *body = u->getBodyModule())
				body->setIndestructible(FALSE);
			u->kill();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVE_NAMED_UNIT_TO")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			st.activeTeamAttacks.erase(u->getID());
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			{
				applyReverseMoveIfArmed(u);
				st.lastScriptMoveGoals[u->getID()] = std::make_pair(*wp->getLocation(), now);
				ai->aiMoveToPosition(wp->getLocation(), CMD_FROM_SCRIPT);
				if (outWaitGoal)
				{
					*outWaitGoal = *wp->getLocation();
					return ActiveSeqRun::WAIT_MOVE_FINISH;
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FOLLOW_WAYPOINTS" || sym == "NAMED_FOLLOW_WAYPOINTS_EXACT" || sym == "NAMED_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		const AsciiString &pathLabel = actStr(a, 1);
		if (u && pathLabel.isNotEmpty() && TheTerrainLogic)
		{
			Waypoint *startWp = nullptr;
			if (sym == "NAMED_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT")
				startWp = TheTerrainLogic->getWaypointByName(actStr(a, 2));
			if (!startWp)
				startWp = TheTerrainLogic->getClosestWaypointOnPath(u->getPosition(), pathLabel);
			if (!startWp)
			{
				for (Waypoint *w = TheTerrainLogic->getFirstWaypoint(); w; w = w->getNext())
				{
					if (w->getPathLabel1().compareNoCase(pathLabel.str()) == 0
					    || w->getPathLabel2().compareNoCase(pathLabel.str()) == 0
					    || w->getPathLabel3().compareNoCase(pathLabel.str()) == 0)
					{
						startWp = w;
						break;
					}
				}
			}
			if (startWp)
			{
				Waypoint *endWp = startWp;
				std::set<const Waypoint *> visited;
				while (endWp && visited.insert(endWp).second && endWp->getNumLinks() > 0)
				{
					Waypoint *nxt = endWp->getLink(0);
					if (!nxt || visited.count(nxt) != 0)
						break;
					endWp = nxt;
				}
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				{
					applyReverseMoveIfArmed(u);
					if (sym == "NAMED_FOLLOW_WAYPOINTS")
						ai->aiFollowWaypointPath(startWp, CMD_FROM_SCRIPT);
					else
						ai->aiFollowWaypointPathExact(startWp, CMD_FROM_SCRIPT);

					const std::pair<ObjectID, std::string> pKey(u->getID(), toLowerStr(pathLabel.str()));
					st.completedPaths.erase(pKey);
					ActiveWaypointFollow fw;
					fw.finalPos = *endWp->getLocation();
					fw.startedFrame = now;
					st.activePaths[pKey] = fw;

					if (outWaitGoal)
					{
						*outWaitGoal = *endWp->getLocation();
						return ActiveSeqRun::WAIT_WAYPOINT_PATH;
					}
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_STOP")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			st.activeTeamAttacks.erase(u->getID());
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiIdle(CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_ATTACK_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (u && target)
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			{
				leaveForOwnOrder(u, FALSE);		// 0x58E560
				ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FORCE_ATTACK_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (u && target)
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiForceAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FORCE_ATTACK_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			Coord3D loc = *wp->getLocation();
			loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiAttackPosition(&loc, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_EXIT_BUILDING")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (Object *container = u->getContainedBy())
			{
				// Exit synchronously so same-frame MOVE_NAMED_UNIT_TO orders are not overwritten on the next logic frame
				// by AIExitState -> GarrisonContain::exitObjectViaDoor's 1-step door exit path.
				if (ExitInterface *exitIface = container->getObjectExitInterface())
				{
					const ExitDoorType door = exitIface->reserveDoorForExit(u->getTemplate(), u);
					if (door != DOOR_NONE_AVAILABLE)
						exitIface->exitObjectViaDoor(u, door);
					else if (ContainModuleInterface *cm = container->getContain())
						cm->removeFromContain(u, TRUE);
				}
				else if (ContainModuleInterface *cm = container->getContain())
				{
					cm->removeFromContain(u, TRUE);
				}
				if (u->getContainedBy() != nullptr)
				{
					if (AIUpdateInterface *ai = u->getAIUpdateInterface())
						ai->aiExit(container, CMD_FROM_SCRIPT);
					if (u->getContainedBy() != nullptr && outWaitGoal)
						return ActiveSeqRun::WAIT_EXIT_CONTAINER;
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_RECEIVE_UPGRADE")
	{
		// Parameter order verified in tutorial maps: p0 = UpgradeTemplate, p1 = UnitName
		const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(actStr(a, 0).str());
		Object *u = resolveUnit(actStr(a, 1));
		if (!ut && !u)
		{
			ut = resolveUpgradeTemplate(actStr(a, 1).str());
			u = resolveUnit(actStr(a, 0));
		}
		if (ut && u)
			RA3ObjectExtension::giveUpgrade(u, ut);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_CHANGE_OBJECT_STATUS")
	{
		applyStatusChangeToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actBool(a, 2));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_CHANGE_OBJECT_STATUS")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const AsciiString &statusName = actStr(a, 1);
			const Bool on = actBool(a, 2);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				applyStatusChangeToObject(iter.cur(), statusName, on);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_MODELCONDITION_GENERIC")
	{
		applyModelConditionToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actReal(a, 2, 0.0f), TRUE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_CLEAR_MODELCONDITION")
	{
		applyModelConditionToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), 0.0f, FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_AFFECT_OBJECT_PANEL_FLAGS")
	{
		applyPanelFlagToSingleObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actBool(a, 2));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_AFFECT_OBJECT_PANEL_FLAGS")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const AsciiString &flagName = actStr(a, 1);
			const Bool enable = actBool(a, 2);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				applyPanelFlagToSingleObject(iter.cur(), flagName, enable);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "OBJECTLIST_ADDOBJECTTYPE")
	{
		const std::string objNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
		const std::string listKey = toLowerStr(actStr(a, 1).str());
		if (!objNorm.empty() && !listKey.empty())
			st.objectLists[listKey].insert(objNorm);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_RELATES_PLAYER")
	{
		Player *pA = resolvePlayer(actStr(a, 0));
		Player *pB = resolvePlayer(actStr(a, 1));
		if (pA && pB && a->getNumParameters() >= 3)
			pA->setPlayerRelationship(pB, parseScriptRelation(a->getParameter(2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_LOCK_PLAYER_TECH")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const RA3PlayerTech *tech = resolvePlayerTech(actStr(a, 1).str());
		const Bool lock = actBool(a, 2);
		if (tech)
		{
			for (Player *p : players)
				if (p && RA3Player::techManagerOf(p))
					RA3Player::techManagerOf(p)->setTechDisabled(tech, lock);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SPECIAL_POWER_AVAILABILITY")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const std::string normPower = RA3Tutorial::normalizeName(actStr(a, 1).str());
		const AsciiString &availStr = actStr(a, 2);
		Int code = POWER_AVAIL_AVAILABLE;
		if (availStr.compareNoCase("Hidden") == 0)
			code = POWER_AVAIL_HIDDEN;
		else if (availStr.compareNoCase("Disabled") == 0)
			code = POWER_AVAIL_DISABLED;
		for (Player *p : players)
			st.specialPowerAvail[p->getPlayerIndex()][normPower] = code;
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "REGISTER_OBJECT_VS_OBJECT_KILL_RECORDING")
	{
		KillRecordRule rule;
		rule.killerTemplateNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
		if (Player *kp = resolvePlayer(actStr(a, 1)))
			rule.killerPlayerIndex = kp->getPlayerIndex();
		rule.victimTemplateNorm = RA3Tutorial::normalizeName(actStr(a, 2).str());
		if (Player *vp = resolvePlayer(actStr(a, 3)))
			rule.victimPlayerIndex = vp->getPlayerIndex();
		for (const KillRecordRule &existing : st.killRules)
		{
			if (existing.killerPlayerIndex == rule.killerPlayerIndex
			    && existing.victimPlayerIndex == rule.victimPlayerIndex
			    && existing.killerTemplateNorm == rule.killerTemplateNorm
			    && existing.victimTemplateNorm == rule.victimTemplateNorm)
				return ActiveSeqRun::WAIT_NONE;
		}
		st.killRules.push_back(rule);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "STORE_OBJECT_KILL_COUNT_TO_COUNTER")
	{
		const std::string kNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
		Player *kp = resolvePlayer(actStr(a, 1));
		const std::string vNorm = RA3Tutorial::normalizeName(actStr(a, 2).str());
		Player *vp = resolvePlayer(actStr(a, 3));
		const std::string cKey = variableKey(actStr(a, 4));
		const Int kIdx = kp ? kp->getPlayerIndex() : -1;
		const Int vIdx = vp ? vp->getPlayerIndex() : -1;
		Int total = 0;
		Bool known = FALSE;
		for (const KillRecordRule &r : st.killRules)
		{
			if (r.killerPlayerIndex == kIdx && r.victimPlayerIndex == vIdx
			    && r.killerTemplateNorm == kNorm && r.victimTemplateNorm == vNorm)
			{
				total += r.count;
				known = TRUE;
			}
		}
		st.counters[cKey].value = opsOn() && !known ? -1 : total;		// 0x592830: a pair no one asked to count
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISPLAY_TUTORIAL_TEXT")
	{
		RA3Tutorial::showTutorialText(actStr(a, 0).str());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "HIDE_TUTORIAL_TEXT")
	{
		RA3Tutorial::hideTutorialText();
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_MOUSE_HUD_FIXED_ELEMENT")
	{
		RA3Tutorial::setFlashHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_MOUSE_HUD_FIXED_ELEMENT")
	{
		RA3Tutorial::setDisableHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_UI_BUILD_BUTTON")
	{
		RA3Tutorial::setFlashBuildButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_COOP_AI_COMMAND_UI_ENABLED")
	{
		RA3Tutorial::setCoopAIEnabled(actBool(a, 0) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_MISSION_OBJECTIVE_STATUS")
	{
		if (opsOn() && (actInt(a, 1, 0) < 0 || actInt(a, 1, 0) > 3))		// 0x559FA0
			return ActiveSeqRun::WAIT_NONE;
		const Int stCode = std::max(0, std::min(3, actInt(a, 1, 0)));
		// Retail MissionObjective::setStatus (0x004DFB30) suppresses intro/EVA announcements on frames <= 3
		const bool emitPopup = TheGameLogic && TheGameLogic->getFrame() > 3;
		RA3Tutorial::setObjectiveStatus(actStr(a, 0).str(), static_cast<RA3Tutorial::ObjectiveStatus>(stCode), emitPopup);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "RESET_CAMERA")
	{
		const AsciiString &targetName = actStr(a, 0);
		const NamedCamera *nc = TheTacticalView ? findNamedCamera(targetName) : nullptr;
		if (nc)
			resetCameraTo(&nc->lookAt, nc, a);
		else if (TheTacticalView && TheTerrainLogic)
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(targetName))
				resetCameraTo(wp->getLocation(), nullptr, a);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LETTERBOX_BEGIN")
	{
		RA3Tutorial::setLetterbox(true, false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LETTERBOX_BEGIN_WITH_RADAR")
	{
		RA3Tutorial::setLetterbox(true, true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LETTERBOX_END")
	{
		RA3Tutorial::setLetterbox(false, false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FADE_OUT_TO_BLACK")
	{
		RA3Tutorial::fadeToBlack(actReal(a, 0, 1.0f));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FADE_IN_FROM_BLACK")
	{
		RA3Tutorial::fadeInFromBlack(actReal(a, 0, 1.0f));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "HUMAN_IMPASSABLE_AREA")
	{
		const AsciiString &area = actStr(a, 0);
		if (area.isNotEmpty())
		{
			if (actBool(a, 1))
				st.activeImpassableAreas.insert(area.str());
			else
				st.activeImpassableAreas.erase(area.str());
			if (opsOn())
				closeAreaToHumans(area, actBool(a, 1));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_SWITCH_BORDER")
	{
		switchMapBorder(actInt(a, 0, 0));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_REVEAL_ALL_PERM")
	{
		if (ThePartitionManager)
		{
			std::vector<Player *> targets;
			resolveTargetPlayers(actStr(a, 0), targets);
			for (Player *p : targets)
				ThePartitionManager->revealMapForPlayerPermanently(p->getPlayerIndex());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_REVEAL_ALL_UNDO_PERM")
	{
		if (ThePartitionManager)
		{
			std::vector<Player *> targets;
			resolveTargetPlayers(actStr(a, 0), targets);
			for (Player *p : targets)
				ThePartitionManager->undoRevealMapForPlayerPermanently(p->getPlayerIndex());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_UNDO_REVEAL_PERMANENTLY_AT_WAYPOINT")
	{
		if (ThePartitionManager)
		{
			const std::string key = toLowerStr(actStr(a, 0).str());
			auto it = st.namedReveals.find(key);
			if (it != st.namedReveals.end() && it->second.area.isNotEmpty())
			{
				lookAtArea(it->second, FALSE);
				st.namedReveals.erase(it);
			}
			else if (it != st.namedReveals.end())
			{
				ThePartitionManager->undoShroudReveal(it->second.x, it->second.y, it->second.radius, it->second.playerMask);
				st.namedReveals.erase(it);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DESELECT")
	{
		const ScriptSelects free(st.selectionLocked);
		if (TheInGameUI)
			TheInGameUI->deselectAllDrawables();
		if (ThePlayerList && TheAI)
		{
			Player *local = ThePlayerList->getLocalPlayer();
			if (RA3GroupOrders::withoutGroups() && RA3Player::of(local))
				RA3Player::of(local)->selectOnly(nullptr);
			else if (local)
			{
				AIGroupPtr empty = TheAI->createGroup();
				if (empty)
				{
#if RETAIL_COMPATIBLE_AIGROUP
					local->setCurrentlySelectedAIGroup(empty);
					TheAI->destroyGroup(empty);
#else
					local->setCurrentlySelectedAIGroup(empty.Peek());
#endif
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ATTACK_MOVE_TEAM_TO_NAMED_OBJECT")
	{
		std::vector<Object *> members;
		Object *target = resolveUnit(actStr(a, 1));
		if (target && collectActionTeamMembers(actStr(a, 0), members))
		{
			const Coord3D dst = effectiveObjectPosition(target);
			for (Object *m : members)
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					ai->aiAttackMoveToPosition(&dst, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ALLOW_DISALLOW_ONE_UPGRADE")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const std::string upgNorm = RA3Tutorial::normalizeName(actStr(a, 1).str());
		const Bool allow = actBool(a, 2);
		if (!upgNorm.empty())
		{
			for (Player *p : players)
			{
				if (allow)
					st.disallowedUpgrades[p->getPlayerIndex()].erase(upgNorm);
				else
					st.disallowedUpgrades[p->getPlayerIndex()].insert(upgNorm);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_MAKE_BASE")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		if (p)
			st.aiMakeBasePlayers.insert(p->getPlayerIndex());
		if (RA3AI::campaignSkirmishAINew() && TheTerrainLogic)
		{
			Waypoint *wp = a->getNumParameters() >= 2 ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
			if (!wp && !p && a->getNumParameters() >= 1)
			{
				p = st.currentSidePlayer;
				wp = TheTerrainLogic->getWaypointByName(actStr(a, 0));
			}
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
			{
				if (wp)
					ra3ai->makeBaseAt(*wp->getLocation());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_SET_FAVORED_ENEMY")
	{
		if (RA3AI::campaignSkirmishAINew())
		{
			Player *aiP = resolvePlayer(actStr(a, 0));
			Player *enemyP = resolvePlayer(actStr(a, 1));
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
				if (enemyP)
					ra3ai->setFavoredEnemy(enemyP->getPlayerIndex());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_USE_REBUILD_SYSTEM")
	{
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
				ra3ai->setUseRebuildSystem(actBool(a, 1, TRUE));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_USE_REPAIRS")
	{
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
				ra3ai->setUseRepairs(actBool(a, 1, TRUE));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "VICTORY_SCREEN")
	{
		st.scriptResult = "victory";
		if (RA3CampaignData5::campaignMissionR3On())
			RA3CampaignData5::notifyMissionVictory();
		if (RA3Tutorial::isActive() && RA3Tutorial::state().lesson >= 1)
			RA3Tutorial::setLessonCompleted(RA3Tutorial::state().lesson, true, false);
		if (opsOn())		// 0x58D3E0: it does not end the game; nothing stays selected, EVA is quiet, the computers stop
		{
			if (TheInGameUI)
				TheInGameUI->deselectAllDrawables();
			if (TheEva)
				TheEva->setEvaEnabled(FALSE);
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				if (RA3AIPlayer *computer = RA3AIPlayer::of(ThePlayerList->getNthPlayer(i)))
					computer->setSkirmishAIPaused(TRUE);
		}
		else if (st.pendingExitFrame == 0)
			st.pendingExitFrame = now + 50; // ~3.3s fallback in case QUICKVICTORY does not follow
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "QUICKVICTORY")
	{
		st.scriptResult = "victory";
		if (RA3CampaignData5::campaignMissionR3On())
			RA3CampaignData5::notifyMissionVictory();
		if (RA3Tutorial::isActive() && RA3Tutorial::state().lesson >= 1)
			RA3Tutorial::setLessonCompleted(RA3Tutorial::state().lesson, true, false);
		st.pendingExitFrame = now + 1;
		return ActiveSeqRun::WAIT_NONE;
	}

	// 0x5916F0, 0x591670: nothing for one that is on its way
	if (sym == "GATE_OPEN" || sym == "GATE_CLOSE")
	{
		if (RA3GateOpenAndCloseBehavior *gate = opsOn() ? RA3GateOpenAndCloseBehavior::of(resolveUnit(actStr(a, 0))) : nullptr)
		{
			if (sym == "GATE_OPEN")
				gate->open();
			else
				gate->close();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// 0x591770
	if (sym == "TEAM_NEEDS_OPEN_GATE")
	{
		const Team *team = opsOn() ? resolveTeam(actStr(a, 0)) : nullptr;
		const Object *gate = team ? resolveUnit(actStr(a, 1)) : nullptr;
		if (gate)
			setTeamNeedsGate(team->getID(), gate->getID(), actBool(a, 2));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_UI_BUILD_BUTTON")
	{
		RA3Tutorial::setDisableBuildButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_UI_PLAYER_POWER_BUTTON")
	{
		RA3Tutorial::setFlashPowerButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "HIDE_UI")
	{
		RA3Tutorial::setUIHidden(true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SHOW_UI")
	{
		RA3Tutorial::setUIHidden(false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLACE_AI_BEACON_LOCATION" || sym == "PLACE_AI_BEACON_OBJECT")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		Int bType = actInt(a, 1, 0);
		const AsciiString &bStr = actStr(a, 1);
		if (bStr.compareNoCase("HoldPosition") == 0 || bStr.compareNoCase("HOLD_POSITION") == 0)
			bType = RA3AIPlayer::BEACON_HOLD_POSITION;
		else if (bStr.compareNoCase("HoldObject") == 0 || bStr.compareNoCase("HOLD_OBJECT") == 0)
			bType = RA3AIPlayer::BEACON_HOLD_OBJECT;
		else if (bStr.compareNoCase("Assault") == 0 || bStr.compareNoCase("ASSAULT") == 0)
			bType = RA3AIPlayer::BEACON_ASSAULT;
		if (p)
			st.activeAIBeacons[p->getPlayerIndex()] = 1;
		const Coord3D *locPtr = nullptr;
		ObjectID targetId = INVALID_ID;
		if (sym == "PLACE_AI_BEACON_LOCATION")
		{
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (wp)
				locPtr = wp->getLocation();
		}
		else
		{
			if (Object *u = resolveUnit(actStr(a, 2)))
			{
				targetId = u->getID();
				locPtr = u->getPosition();
			}
		}
		if (locPtr && TheRadar)
			TheRadar->createEvent(locPtr, RADAR_EVENT_BEACON_PULSE);
		if (RA3AI::campaignSkirmishAINew() && (locPtr || targetId != INVALID_ID))
		{
			const Int dir = bType == RA3AIPlayer::BEACON_HOLD_POSITION ? RA3AIPlayer::DIR_HOLD_POSITION
			              : bType == RA3AIPlayer::BEACON_HOLD_OBJECT ? RA3AIPlayer::DIR_HOLD_OBJECT
			              : RA3AIPlayer::DIR_ASSAULT;
			if (RA3AIPlayer *selfAI = RA3AIPlayer::of(p))
				selfAI->setStrategicDirective(dir, bType, locPtr, targetId);
			for (RA3AIPlayer *allyAI : RA3AIPlayer::livePlayers())
			{
				if (!allyAI || allyAI->ownerPlayer() == p || !p || !p->getDefaultTeam())
					continue;
				if (allyAI->isCoopAllowed() && (!RA3AI::coopPartnerOn() || (allyAI->getPersonality() && allyAI->getPersonality()->coopPersonality)) && allyAI->ownerPlayer() && allyAI->ownerPlayer()->getRelationship(p->getDefaultTeam()) == ALLIES)
					allyAI->setStrategicDirective(dir, bType, locPtr, targetId);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LOOK_TOWARD_OBJECT")
	{
		if (TheTacticalView)
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Int ms = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 1, 0.0f)) * 1000.0f));
				const Int holdMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
				const Real easeInMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
				const Real easeOutMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
				TheTacticalView->rotateCameraTowardObject(u->getID(), ms, holdMs, easeInMs, easeOutMs);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LOCK_CAMERA_SCROLL")
	{
		st.cameraScrollLocked = actBool(a, 0);
		if (st.cameraScrollLocked && TheLookAtTranslator && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
		{
			const char *uiOld = GGC_LOGIC_ENV("GGC_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
			if (!(uiOld != nullptr && uiOld[0] == '1'))
				TheLookAtTranslator->stopScrolling();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FACE_NAMED")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			const Coord3D dst = effectiveObjectPosition(target);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					{
						leaveForOwnOrder(m, TRUE);
						ai->aiFacePosition(&dst, CMD_FROM_SCRIPT);
					}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FACE_WAYPOINT")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (t && wp)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					{
						leaveForOwnOrder(m, TRUE);		// 0x57D160
						ai->aiFacePosition(wp->getLocation(), CMD_FROM_SCRIPT);
					}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_REBUILD_SYSTEM_SCAN")
	{
		if (RA3AI::campaignSkirmishAINew())
		{
			if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
				ra3ai->scanRebuildSystem();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (campaignScriptsP5On())
	{
		auto spawnReinforcementTeamAt = [&](const AsciiString &teamName, const Coord3D &destination, Bool atStructure = FALSE)
		{
			if (!TheTeamFactory || !TheThingFactory)
				return;
			TeamPrototype *proto = resolveTeamPrototype(teamName);
			if (!proto)
				return;
			const TeamTemplateInfo *pInfo = proto->getTemplateInfo();
			if (!pInfo)
				return;
			Coord3D origin = destination;
			bool moveAfterSpawn = false;
			if (TheTerrainLogic && pInfo->m_startReinforceWaypoint.isNotEmpty())
			{
				if (Waypoint *origWp = TheTerrainLogic->getWaypointByName(pInfo->m_startReinforceWaypoint))
				{
					origin = *origWp->getLocation();
					if (origin.x != destination.x || origin.y != destination.y)
						moveAfterSpawn = true;
				}
			}
			Team *theTeam = TheTeamFactory->createInactiveTeam(proto->getName());
			if (!theTeam)
				theTeam = TheTeamFactory->findTeam(proto->getName());
			if (!theTeam)
				return;
			st.createdTeamProtos.insert(proto);
			st.populatedTeams.insert(theTeam);

			Object *transport = nullptr;
			if (pInfo->m_transportUnitType.isNotEmpty())
			{
				if (const ThingTemplate *transTmpl = resolveThingTemplate(pInfo->m_transportUnitType.str()))
				{
					transport = TheThingFactory->newObject(transTmpl, theTeam);
					if (transport)
					{
						Coord3D tPos = origin;
						if (TheTerrainLogic)
							tPos.z = TheTerrainLogic->getGroundHeight(tPos.x, tPos.y);
						transport->setPosition(&tPos);
						transport->setOrientation(0.0f);
						notifyObjectReady(transport);	// (Uprising 0x5975D0's 75B950)
					}
				}
			}

			std::vector<Object *> spawnedMembers;
			Coord3D rowOrigin = origin;
			for (Int i = 0; i < pInfo->m_numUnitsInfo; ++i)
			{
				const ThingTemplate *unitTmpl = resolveThingTemplate(pInfo->m_unitsInfo[i].unitThingName.str());
				if (!unitTmpl)
					continue;
				Object *lastInRow = nullptr;
				for (Int j = 0; j < pInfo->m_unitsInfo[i].maxUnits; ++j)
				{
					Object *obj = TheThingFactory->newObject(unitTmpl, theTeam);
					if (!obj)
						continue;
					if (RA3ObjectExtension::purchasePriceOn() && obj->getControllingPlayer())
						RA3ObjectExtension::setPurchasePrice(obj, static_cast<Real>(unitTmpl->calcCostToBuild(obj->getControllingPlayer())));
					Coord3D pos = rowOrigin;
					const Real radius = opsOn() ? obj->getGeometryInfo().getMajorRadius() : std::max(8.0f, obj->getGeometryInfo().getMajorRadius());
					pos.x = rowOrigin.x + 2.25f * static_cast<Real>(j) * radius;
					// (0x58D8E0, 0x691120) in a building: the nearest place it may stand
					if (atStructure && !moveAfterSpawn && RA3Pathfinder::get())
						if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
							RA3Pathfinder::get()->adjustGoalNearestRA3(obj, ai->getPathfindLocoProps(), &pos, FALSE);
					if (TheTerrainLogic)
						pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					obj->setPosition(&pos);
					obj->setOrientation(0.0f);
					notifyObjectReady(obj);	// (Uprising 0x5975D0's 75B950: before its rank)
					if (pInfo->m_veterancy > LEVEL_REGULAR)
					{
						if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(obj))
							ra3Xp->setMinVeterancyLevel(pInfo->m_veterancy, FALSE);
						else if (obj->getExperienceTracker())
							obj->getExperienceTracker()->setMinVeterancyLevel(pInfo->m_veterancy, FALSE);
					}
					if (opsOn())
						equipReinforcement(obj, proto->getName(), i);
					spawnedMembers.push_back(obj);
					lastInRow = obj;
				}
				if (lastInRow)
					rowOrigin.y += 2.0f * (opsOn() ? lastInRow->getGeometryInfo().getMajorRadius() : std::max(8.0f, lastInRow->getGeometryInfo().getMajorRadius()));
			}

			if (pInfo->m_teamStartsFull)
			{
				std::vector<Object *> containers;
				if (transport && transport->getContain())
					containers.push_back(transport);
				for (Object *m : spawnedMembers)
					if (m && m != transport && m->isKindOf(KINDOF_TRANSPORT) && m->getContain())
						containers.push_back(m);
				size_t cIdx = 0;
				for (Object *m : spawnedMembers)
				{
					if (!m || m->isKindOf(KINDOF_TRANSPORT) || containers.empty())
						continue;
					while (cIdx < containers.size())
					{
						ContainModuleInterface *cm = containers[cIdx]->getContain();
						if (cm && cm->getContainCount() < cm->getContainMax())
						{
							instantContainObject(m, containers[cIdx]);
							break;
						}
						++cIdx;
					}
				}
			}

			theTeam->setActive();
			// (0x58D8E0 -> 0x833E80) GGC_RA3_TEAMMOVE_OLD=1: each to the very place
			if (moveAfterSpawn && RA3GroupOrders::teamsOwn())
			{
				const std::vector<Object *> members = commandableMembers(theTeam);
				if (TeamOrder group{members})
					RA3GroupOrders::send(members, destination, FALSE, CMD_FROM_SCRIPT);
			}
			else if (moveAfterSpawn)
			{
				for (DLINK_ITERATOR<Object> it = theTeam->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					if (m && !m->isEffectivelyDead() && m->getContainedBy() == nullptr)
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiMoveToPosition(&destination, CMD_FROM_SCRIPT);
				}
			}
		};

		auto findScriptInGroupTree = [](RA3ScriptGroup *grpHead, const std::string &targetKey, auto &selfRef) -> RA3Script *
		{
			for (RA3ScriptGroup *g = grpHead; g; g = g->getNext())
			{
				for (RA3Script *s = g->getScript(); s; s = s->getNext())
					if (normalizeScriptKey(s->getName()) == targetKey)
						return s;
				if (g->getFirstChildGroup())
					if (RA3Script *found = selfRef(g->getFirstChildGroup(), targetKey, selfRef))
						return found;
			}
			return nullptr;
		};

		auto findScriptByNameAllSides = [&](const AsciiString &rawName, Player **outOwnerSide) -> RA3Script *
		{
			if (!TheSidesList || rawName.isEmpty())
				return nullptr;
			const std::string targetKey = normalizeScriptKey(rawName);
			RA3Script *fallback = nullptr;
			Player *fallbackOwner = nullptr;
			for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
			{
				SidesInfo *si = TheSidesList->getSideInfo(i);
				RA3ScriptList *sl = si ? sideScriptList(i) : nullptr;
				if (!sl)
					continue;
				Player *sideP = resolvePlayer(si->getDict()->getAsciiString(TheKey_playerName));
				if (!sideP && ThePlayerList && i < ThePlayerList->getPlayerCount())
					sideP = ThePlayerList->getNthPlayer(i);
				RA3Script *hit = nullptr;
				for (RA3Script *s = sl->getScript(); s; s = s->getNext())
				{
					if (normalizeScriptKey(s->getName()) == targetKey)
					{
						hit = s;
						break;
					}
				}
				if (!hit)
					hit = findScriptInGroupTree(sl->getScriptGroup(), targetKey, findScriptInGroupTree);
				if (hit)
				{
					if (sideP == st.currentSidePlayer)
					{
						if (outOwnerSide)
							*outOwnerSide = sideP;
						return hit;
					}
					if (!fallback)
					{
						fallback = hit;
						fallbackOwner = sideP;
					}
				}
			}
			if (outOwnerSide)
				*outOwnerSide = fallbackOwner;
			return fallback;
		};

		auto spawnObjectOnTeam = [&](const AsciiString &unitName, const AsciiString &tmplName, const AsciiString &teamName,
		                             const Coord3D &spawnPos, Real angleRad) -> Object *
		{
			if (!TheThingFactory)
				return nullptr;
			const ThingTemplate *tmpl = resolveThingTemplate(tmplName.str());
			Team *team = resolveTeam(teamName);
			if (!team && st.currentSidePlayer)
				team = st.currentSidePlayer->getDefaultTeam();
			if (!team && ThePlayerList && ThePlayerList->getLocalPlayer())
				team = ThePlayerList->getLocalPlayer()->getDefaultTeam();
			if (!tmpl || !team)
				return nullptr;
			Object *obj = TheThingFactory->newObject(tmpl, team);
			if (!obj)
				return nullptr;
			if (RA3ObjectExtension::purchasePriceOn() && obj->getControllingPlayer())
				RA3ObjectExtension::setPurchasePrice(obj, static_cast<Real>(tmpl->calcCostToBuild(obj->getControllingPlayer())));
			Coord3D pos = spawnPos;
			if (TheTerrainLogic)
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			obj->setPosition(&pos);
			obj->setOrientation(angleRad);
			obj->setProducer(nullptr);
			if (unitName.isNotEmpty() && unitName.compareNoCase("<This Object>") != 0)
			{
				const char *slash = strchr(unitName.str(), '/');
				const AsciiString cleanName((slash && slash[1] != '\0') ? (slash + 1) : unitName.str());
				transferObjectName(cleanName, obj);
				st.unitRefs[normalizeScriptKey(unitName)] = obj->getID();
				st.unitRefs[normalizeScriptKey(cleanName)] = obj->getID();
			}
			if (Player *owner = obj->getControllingPlayer())
			{
				if (obj->isKindOf(KINDOF_STRUCTURE))
				{
					if (!RA3Player::footprintWhenBuilt())
						TheAI->pathfinder()->addObjectToPathfindMap(obj);
					owner->onStructureCreated(nullptr, obj);
					owner->onStructureConstructionComplete(nullptr, obj, FALSE);
				}
				else
				{
					owner->onUnitCreated(nullptr, obj);
				}
			}
			st.populatedTeams.insert(team);
			if (team->getPrototype())
				st.createdTeamProtos.insert(team->getPrototype());
			notifyObjectReady(obj);	// (Uprising 0x5A1750's 75B950)
			return obj;
		};

		auto findNearestMatchingObject = [&](const Coord3D *anchor, const AsciiString &typeOrList, Player *onlyOwner) -> Object *
		{
			if (!TheGameLogic || typeOrList.isEmpty())
				return nullptr;
			Object *best = nullptr;
			Real bestD2 = 1.0e30f;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead())
					continue;
				if (onlyOwner && obj->getControllingPlayer() != onlyOwner)
					continue;
				if (!objectMatchesTypeOrList(obj, typeOrList))
					continue;
				if (!anchor)
					return obj;
				const Coord3D p = effectiveObjectPosition(obj);
				const Real dx = p.x - anchor->x;
				const Real dy = p.y - anchor->y;
				const Real d2 = dx * dx + dy * dy;
				if (d2 < bestD2)
				{
					bestD2 = d2;
					best = obj;
				}
			}
			return best;
		};

		auto computeTeamCentroid = [](Team *t, Coord3D &outCenter) -> bool
		{
			if (!t)
				return false;
			outCenter = {0.0f, 0.0f, 0.0f};
			Int n = 0;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *m = it.cur();
				if (m && !m->isEffectivelyDead())
				{
					const Coord3D p = effectiveObjectPosition(m);
					outCenter.x += p.x;
					outCenter.y += p.y;
					outCenter.z += p.z;
					++n;
				}
			}
			if (n <= 0)
				return false;
			outCenter.x /= static_cast<Real>(n);
			outCenter.y /= static_cast<Real>(n);
			outCenter.z /= static_cast<Real>(n);
			return true;
		};

		if (sym == "UNIT_IDLE_FOR_FRAMECOUNT" || sym == "TEAM_IDLE_FOR_FRAMECOUNT")
		{
			const Int frames = std::max(0, actInt(a, 1, 0));
			if (sym == "UNIT_IDLE_FOR_FRAMECOUNT")
			{
				if (Object *u = resolveUnit(actStr(a, 0)))
					if (AIUpdateInterface *ai = u->getAIUpdateInterface())
						ai->aiIdle(CMD_FROM_SCRIPT);
			}
			else if (Team *t = resolveTeam(actStr(a, 0)))
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiIdle(CMD_FROM_SCRIPT);
			}
			if (outWaitGoal && frames > 0)
			{
				outWaitGoal->x = static_cast<Real>(frames);
				return ActiveSeqRun::WAIT_IDLE_FRAMES;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_IDLE_FOR_SECONDS" || sym == "TEAM_IDLE_FOR_SECONDS")
		{
			const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
			const Int frames = static_cast<Int>(std::ceil(sec * LOGICFRAMES_PER_SECOND));
			if (sym == "UNIT_IDLE_FOR_SECONDS")
			{
				if (Object *u = resolveUnit(actStr(a, 0)))
					if (AIUpdateInterface *ai = u->getAIUpdateInterface())
						ai->aiIdle(CMD_FROM_SCRIPT);
			}
			else if (Team *t = resolveTeam(actStr(a, 0)))
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiIdle(CMD_FROM_SCRIPT);
			}
			if (outWaitGoal && frames > 0)
			{
				outWaitGoal->x = static_cast<Real>(frames);
				return ActiveSeqRun::WAIT_IDLE_FRAMES;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_UNIT_HEALTH_PERCENTAGE_TO_COUNTER")
		{
			// IDA 0x5927A0: 0 if dead/<=0, else max(1, (Int)(curHp / maxHp * 100.0f))
			Object *u = resolveUnit(actStr(a, 0));
			const std::string cKey = variableKey(actStr(a, 1));
			Int pct = 0;
			if (u && !u->isEffectivelyDead() && u->getBodyModule())
			{
				const Real maxHp = u->getBodyModule()->getMaxHealth();
				const Real curHp = u->getBodyModule()->getHealth();
				if (maxHp > 0.0f && curHp > 0.0f)
					pct = std::max(1, static_cast<Int>((curHp / maxHp) * 100.0f));
			}
			st.counters[cKey].value = pct;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_PLAYER_OWNERSHIP_OF_TYPE_COUNTER" || sym == "SET_PLAYER_OWNERSHIP_OF_TYPE_COUNTER_INCLUDE_DEAD")
		{
			const AsciiString &typeOrList = actStr(a, 0);
			Player *p = resolvePlayer(actStr(a, 1));
			const std::string cKey = variableKey(actStr(a, 2));
			const bool includeDead = (sym == "SET_PLAYER_OWNERSHIP_OF_TYPE_COUNTER_INCLUDE_DEAD");
			Int count = 0;
			if (p && typeOrList.isNotEmpty() && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (obj->getControllingPlayer() != p)
						continue;
					if (!includeDead && obj->isEffectivelyDead())
						continue;
					if (objectMatchesTypeOrList(obj, typeOrList))
						++count;
				}
				if (includeDead)
				{
					auto kIt = st.lostObjectTypes.find(p->getPlayerIndex());
					auto bIt = st.builtCountsByPlayer.find(p->getPlayerIndex());
					if (bIt != st.builtCountsByPlayer.end() && kIt != st.lostObjectTypes.end())
					{
						Int builtTotal = 0;
						if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
						{
							auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
							if (lIt != st.objectLists.end())
								for (const std::string &entry : lIt->second)
								{
									auto bc = bIt->second.find(entry);
									if (bc != bIt->second.end())
										builtTotal += bc->second;
								}
						}
						else
						{
							auto bc = bIt->second.find(RA3Tutorial::normalizeName(typeOrList.str()));
							if (bc != bIt->second.end())
								builtTotal = bc->second;
						}
						if (builtTotal > count)
							count = builtTotal;
					}
				}
			}
			st.counters[cKey].value = count;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "LINK_MISSION_HOT_SPOT_TO_OBJECT")
		{
			if (actBool(a, 2, TRUE))
			{
				if (Object *u = resolveUnit(actStr(a, 1)))
					RA3Tutorial::linkHotSpotObject(actStr(a, 0).str(), u->getID());
			}
			else
			{
				RA3Tutorial::unlinkHotSpot(actStr(a, 0).str());
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "LINK_MISSION_OBJECTIVE_TO_WAYPOINT_WITH_CATEGORY")
		{
			// IDA 0x56EE30: p0=objectiveId, p1=waypoint, p2=shouldLink, p3=categoryStr
			const AsciiString &objId = actStr(a, 0);
			if (!actBool(a, 2, TRUE))
			{
				RA3Tutorial::unlinkObjective(objId.str());
			}
			else if (TheTerrainLogic)
			{
				if (actStr(a, 3).isNotEmpty())
					RA3Tutorial::setObjectiveCategory(objId.str(), actStr(a, 3).str());
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
					RA3Tutorial::linkObjectivePosition(objId.str(), *wp->getLocation());
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "LINK_MISSION_OBJECTIVE_TO_OBJECT_WITH_CATEGORY")
		{
			// IDA 0x592570: p0=objectiveId, p1=unit, p2=shouldLink, p3=categoryStr
			const AsciiString &objId = actStr(a, 0);
			if (!actBool(a, 2, TRUE))
			{
				RA3Tutorial::unlinkObjective(objId.str());
			}
			else
			{
				if (actStr(a, 3).isNotEmpty())
					RA3Tutorial::setObjectiveCategory(objId.str(), actStr(a, 3).str());
				if (Object *u = resolveUnit(actStr(a, 1)))
					RA3Tutorial::linkObjectiveObject(objId.str(), u->getID());
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "DISPLAY_COUNTDOWN_TIMER")
		{
			RA3Tutorial::showCountdownTimer(actStr(a, 0).str(), actStr(a, 1).str());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "HIDE_COUNTDOWN_TIMER")
		{
			RA3Tutorial::hideCountdownTimer(actStr(a, 0).str());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "DISPLAY_COUNTER")
		{
			RA3Tutorial::showCounter(actStr(a, 0).str(), actStr(a, 1).str());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "HIDE_COUNTER")
		{
			RA3Tutorial::hideCounter(actStr(a, 0).str());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SHOW_MILITARY_CAPTION")
		{
			RA3Tutorial::showMilitaryCaption(actStr(a, 0).str(), actReal(a, 1, 5.0f));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "FREEZE_TIME" || sym == "UNFREEZE_TIME")
		{
			// Note: Zero Hour's ScriptEngine::doFreezeTime() halts GameLogic::m_frame altogether, which deadlocks RA3 sequential
			// script waits and frame-based countdown timers before UNFREEZE_TIME can ever be reached (e.g. Tutorial Lesson 1 & campaign
			// talking-head intros). Keep m_frame advancing cleanly while cinematic input-disable/letterbox actions gate player control.
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CREATE_NAMED_ON_TEAM_AT_WAYPOINT")
		{
			if (TheTerrainLogic)
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 3)))
					spawnObjectOnTeam(actStr(a, 0), actStr(a, 1), actStr(a, 2), *wp->getLocation(), 0.0f);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CREATE_NAMED_ON_TEAM_AT_WAYPOINT_WITH_ORIENTATION")
		{
			if (TheTerrainLogic)
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 3)))
					spawnObjectOnTeam(actStr(a, 0), actStr(a, 1), actStr(a, 2), *wp->getLocation(), actReal(a, 4, 0.0f));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CREATE_UNNAMED_ON_TEAM_AT_WAYPOINT")
		{
			if (TheTerrainLogic)
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 2)))
					spawnObjectOnTeam(AsciiString::TheEmptyString, actStr(a, 0), actStr(a, 1), *wp->getLocation(), 0.0f);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_SPAWN_NAMED_OBJECT_ON_TEAM_AT_NAMED_OBJECT_LOCATION")
		{
			if (Object *atObj = resolveUnit(actStr(a, 3)))
				spawnObjectOnTeam(actStr(a, 0), actStr(a, 1), actStr(a, 2), effectiveObjectPosition(atObj), atObj->getOrientation());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_REF_TO_NEREST_TEAM_OF_UNNAMED_TYPE_OWNED_BY_PLAYER")
		{
			const AsciiString &typeOrList = actStr(a, 0);
			Player *owner = resolvePlayer(actStr(a, 1));
			Team *nearTeam = resolveTeam(actStr(a, 2));
			const AsciiString &refName = actStr(a, 3);
			if (owner && refName.isNotEmpty() && TheGameLogic)
			{
				Coord3D anchor = {0.0f, 0.0f, 0.0f};
				const bool hasAnchor = computeTeamCentroid(nearTeam, anchor);
				Object *best = nullptr;
				Real bestD2 = 1.0e30f;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != owner)
						continue;
					if (obj->getName().isNotEmpty())
						continue;
					if (!objectMatchesTypeOrList(obj, typeOrList))
						continue;
					if (!hasAnchor)
					{
						best = obj;
						break;
					}
					const Real dx = obj->getPosition()->x - anchor.x;
					const Real dy = obj->getPosition()->y - anchor.y;
					const Real d2 = dx * dx + dy * dy;
					if (d2 < bestD2)
					{
						bestD2 = d2;
						best = obj;
					}
				}
				if (!best)
					best = findNearestMatchingObject(hasAnchor ? &anchor : nullptr, typeOrList, owner);
				if (best)
				{
					st.unitRefs[normalizeScriptKey(refName)] = best->getID();
					if (best->getName().isEmpty())
						transferObjectName(refName, best);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_PLAYERS_NEAREST_UNIT_OF_TYPE_TO_REFERENCE")
		{
			const AsciiString &typeOrList = actStr(a, 0);
			Team *nearTeam = resolveTeam(actStr(a, 1));
			const AsciiString &refName = actStr(a, 2);
			Player *owner = (nearTeam && nearTeam->getControllingPlayer()) ? nearTeam->getControllingPlayer() : st.currentSidePlayer;
			if (refName.isNotEmpty())
			{
				Coord3D anchor = {0.0f, 0.0f, 0.0f};
				const bool hasAnchor = computeTeamCentroid(nearTeam, anchor);
				if (Object *best = findNearestMatchingObject(hasAnchor ? &anchor : nullptr, typeOrList, owner))
				{
					st.unitRefs[normalizeScriptKey(refName)] = best->getID();
					if (best->getName().isEmpty())
						transferObjectName(refName, best);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_SET_MAX_HEALTH")
		{
			// IDA 0x585B60: p0=unit, p1=maxHealthInt, p2=healToFullBool
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				if (BodyModuleInterface *body = u->getBodyModule())
				{
					const Real newMax = std::max(1.0f, actReal(a, 1, 100.0f));
					const Bool healFull = actBool(a, 2, TRUE);
					body->setMaxHealth(newMax, healFull ? FULLY_HEAL : PRESERVE_RATIO);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_HEALTH")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const Real pct = std::max(0.0f, std::min(100.0f, actReal(a, 1, 100.0f)));
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					if (m && !m->isEffectivelyDead())
						if (BodyModuleInterface *body = m->getBodyModule())
							body->internalChangeHealth(std::max(1.0f, body->getMaxHealth() * (pct / 100.0f)) - body->getHealth());
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "DAMAGE_MEMBERS_OF_TEAM")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const Real dmg = std::max(0.0f, actReal(a, 1, 0.0f));
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
				{
					if (m && !m->isEffectivelyDead())
					{
						DamageInfo di;
						di.in.m_damageType = DAMAGE_UNRESISTABLE;
						di.in.m_deathType = DEATH_NORMAL;
						di.in.m_sourceID = INVALID_ID;
						di.in.m_amount = dmg;
						m->attemptDamage(&di);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_KILL")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
				{
					if (m && !m->isEffectivelyDead())
					{
						if (BodyModuleInterface *body = m->getBodyModule())
							body->setIndestructible(FALSE);
						m->kill();
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_KILL_ALL_IN_AREA")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			if (trig && TheGameLogic)
			{
				std::vector<Object *> victims;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->isKindOf(KINDOF_INERT))
						continue;
					if (p && obj->getControllingPlayer() != p)
						continue;
					if (p && obj->getID() == RA3Player::of(p)->getRA3SpellBook())
						continue;
					if (isPointInsideTrigger(effectiveObjectPosition(obj), trig))
						victims.push_back(obj);
				}
				for (Object *v : victims)
				{
					if (BodyModuleInterface *body = v->getBodyModule())
						body->setIndestructible(FALSE);
					v->kill();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SELL_OBJECT")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				if (TheBuildAssistant)
					TheBuildAssistant->sellObject(u);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_SELL_EVERYTHING")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (p && TheBuildAssistant && TheGameLogic)
			{
				std::vector<Object *> structures;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p && obj->isKindOf(KINDOF_STRUCTURE))
						structures.push_back(obj);
				for (Object *s : structures)
					TheBuildAssistant->sellObject(s);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_SET_DISABLED")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const AsciiString &dtypeStr = actStr(a, 1);
				const Bool on = actBool(a, 2);
				DisabledType dt = DISABLED_SCRIPT_DISABLED;
				if (dtypeStr.compareNoCase("EMP") == 0)
					dt = DISABLED_EMP;
				else if (dtypeStr.compareNoCase("HACKED") == 0)
					dt = DISABLED_HACKED;
				else if (dtypeStr.compareNoCase("HELD") == 0)
					dt = DISABLED_HELD;
				else if (dtypeStr.compareNoCase("PARALYZED") == 0 || dtypeStr.compareNoCase("TEMPORARILY_BUSY") == 0)
					dt = DISABLED_PARALYZED;
				else if (dtypeStr.compareNoCase("UNMANNED") == 0)
					dt = DISABLED_UNMANNED;
				else if (dtypeStr.compareNoCase("UNDERPOWERED") == 0)
					dt = DISABLED_SCRIPT_UNDERPOWERED;
				if (on)
					u->setDisabled(dt);
				else
					u->clearDisabled(dt);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "GIVE_PLAYER_UPGRADE")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(actStr(a, 1).str());
			if (p && ut)
				RA3Player::of(p)->addRA3Upgrade(ut, RA3_UPGRADE_STATUS_COMPLETE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_GIVE_EXPERIENCE_POINTS")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(u))
					ra3Xp->addExperiencePoints(actInt(a, 1, 0), FALSE);
				else if (ExperienceTracker *xp = u->getExperienceTracker())
					xp->addExperiencePoints(actInt(a, 1, 0), FALSE);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_EXPERIENCE_POINTS")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const Int pts = actInt(a, 1, 0);
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
						{
							if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(m))
								ra3Xp->setExperienceAndLevel(pts, FALSE);
							else if (m->getExperienceTracker())
								m->getExperienceTracker()->setExperienceAndLevel(pts, FALSE);
						}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_SET_MODELCONDITION")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const AsciiString &s = actStr(a, 1);
				if (s.isNotEmpty())
				{
					applyModelConditionToObject(u, s, 0.0f, actBool(a, 2));
				}
				else
				{
					const Int bit = actInt(a, 1, -1);
					if (bit >= 0 && bit < ModelConditionFlags::NumBits)
					{
						if (actBool(a, 2))
							u->setModelConditionState(static_cast<ModelConditionFlagType>(bit));
						else
							u->clearModelConditionState(static_cast<ModelConditionFlagType>(bit));
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_MODELCONDITION")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const AsciiString &s = actStr(a, 1);
				const Int bit = actInt(a, 1, -1);
				const Bool on = actBool(a, 2);
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					if (!m || m->isEffectivelyDead())
						continue;
					if (s.isNotEmpty())
						applyModelConditionToObject(m, s, 0.0f, on);
					else if (bit >= 0 && bit < ModelConditionFlags::NumBits)
					{
						if (on)
							m->setModelConditionState(static_cast<ModelConditionFlagType>(bit));
						else
							m->clearModelConditionState(static_cast<ModelConditionFlagType>(bit));
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_FLASH_WHITE")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Int sec = actInt(a, 1, 0);
				if (sec > 0)
				{
					st.scriptFlashUntil[u->getID()] = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
					if (Drawable *d = u->getDrawable())
						d->flashAsSelected();
				}
				else
				{
					st.scriptFlashUntil.erase(u->getID());
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_CUSTOM_COLOR")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				if (Drawable *d = u->getDrawable())
					d->setIndicatorColor(static_cast<Color>(actInt(a, 1, 0)));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_ENABLE_HOUSE_COLOR")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				refreshObjectTeamAppearance(u);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_ENABLE_HOUSE_COLOR")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					refreshObjectTeamAppearance(it.cur());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_ATTACK_FOLLOW_WAYPOINTS")
		{
			Object *u = resolveUnit(actStr(a, 0));
			const AsciiString &pathLabel = actStr(a, 1);
			if (u && pathLabel.isNotEmpty() && TheTerrainLogic)
			{
				Waypoint *wp = TheTerrainLogic->getClosestWaypointOnPath(u->getPosition(), pathLabel);
				if (!wp)
					wp = findFinalWaypointOfPath(pathLabel, u->getPosition());
				if (wp)
				{
					if (AIUpdateInterface *ai = u->getAIUpdateInterface())
					{
						ai->aiFollowWaypointPath(wp, CMD_FROM_SCRIPT);
						if (Waypoint *endWp = findFinalWaypointOfPath(pathLabel, u->getPosition()))
						{
							const std::pair<ObjectID, std::string> pKey(u->getID(), toLowerStr(pathLabel.str()));
							st.completedPaths.erase(pKey);
							st.activePaths[pKey] = ActiveWaypointFollow{*endWp->getLocation(), now};
							if (outWaitGoal)
							{
								*outWaitGoal = *endWp->getLocation();
								return ActiveSeqRun::WAIT_WAYPOINT_PATH;
							}
						}
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_ATTACK_MOVE_FOLLOW_WAYPOINTS" || sym == "TEAM_FOLLOW_WAYPOINTS_EXACT" || sym == "TEAM_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			const AsciiString &pathLabel = actStr(a, 1);
			const Bool asTeam = actBool(a, 2, FALSE);
			const Bool exact = (sym == "TEAM_FOLLOW_WAYPOINTS_EXACT") ? TRUE : actBool(a, 3, FALSE);
			Waypoint *explicitStart = (sym == "TEAM_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT" && TheTerrainLogic)
				? TheTerrainLogic->getWaypointByName(actStr(a, 4)) : nullptr;
			if (t && pathLabel.isNotEmpty() && TheTerrainLogic)
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr;
					if (!ai)
						continue;
					Waypoint *wp = explicitStart ? explicitStart : TheTerrainLogic->getClosestWaypointOnPath(m->getPosition(), pathLabel);
					if (!wp)
						wp = findFinalWaypointOfPath(pathLabel, m->getPosition());
					if (!wp)
						continue;
					if (exact)
					{
						if (asTeam)
							ai->aiFollowWaypointPathExactAsTeam(wp, CMD_FROM_SCRIPT);
						else
							ai->aiFollowWaypointPathExact(wp, CMD_FROM_SCRIPT);
					}
					else
					{
						if (asTeam)
							ai->aiFollowWaypointPathAsTeam(wp, CMD_FROM_SCRIPT);
						else
							ai->aiFollowWaypointPath(wp, CMD_FROM_SCRIPT);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_MOVE_TO_NEAREST_OBJECT_OF_TYPE" || sym == "TEAM_ATTACK_MOVE_TOWARDS_NEAREST_OBJECT_TYPE"
		    || sym == "ATTACK_MOVE_TEAM_TO_NEAREST_OBJECT_OF_TYPE_OF_PLAYER")
		{
			Team *t = resolveTeam(actStr(a, 0));
			const AsciiString &typeOrList = actStr(a, 1);
			Player *onlyOwner = (sym == "ATTACK_MOVE_TEAM_TO_NEAREST_OBJECT_OF_TYPE_OF_PLAYER") ? resolvePlayer(actStr(a, 2)) : nullptr;
			if (t && typeOrList.isNotEmpty())
			{
				Coord3D center = {0.0f, 0.0f, 0.0f};
				const bool hasCenter = computeTeamCentroid(t, center);
				if (Object *target = findNearestMatchingObject(hasCenter ? &center : nullptr, typeOrList, onlyOwner))
				{
					const Coord3D dst = effectiveObjectPosition(target);
					for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					{
						Object *m = it.cur();
						if (AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr)
						{
							if (sym == "TEAM_MOVE_TO_NEAREST_OBJECT_OF_TYPE")
								ai->aiMoveToPosition(&dst, CMD_FROM_SCRIPT);
							else
								ai->aiAttackMoveToPosition(&dst, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
						}
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_HUNT")
		{
			huntAsBefore(resolveUnit(actStr(a, 0)));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_HUNT")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					huntAsBefore(it.cur());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GUARD_AREA")
		{
			Team *t = resolveTeam(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			if (t && trig)
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiGuardArea(trig, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GUARD_AREA_FROM_POSITION")
		{
			Team *t = resolveTeam(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (t)
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr;
					if (!ai)
						continue;
					if (wp)
						ai->aiGuardPosition(wp->getLocation(), GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
					else if (trig)
						ai->aiGuardArea(trig, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GUARD_OBJECT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Object *target = resolveUnit(actStr(a, 1));
			if (t && target)
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiGuardObject(target, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_TELEPORT_TO_WAYPOINT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
			if (t && wp)
			{
				Int idx = 0;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				{
					Object *m = it.cur();
					if (!m || m->isEffectivelyDead())
						continue;
					if (Object *container = m->getContainedBy())
						if (ContainModuleInterface *cm = container->getContain())
							cm->removeFromContain(m, TRUE);
					Coord3D pos = *wp->getLocation();
					pos.x += static_cast<Real>(idx % 4) * 20.0f;
					pos.y += static_cast<Real>(idx / 4) * 20.0f;
					if (TheTerrainLogic)
						pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiIdle(CMD_FROM_SCRIPT);
					m->setPosition(&pos);
					++idx;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_MERGE_INTO_TEAM")
		{
			Team *src = resolveTeam(actStr(a, 0));
			Team *dst = resolveTeam(actStr(a, 1));
			if (src && dst && src != dst)
			{
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = src->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
					transferObjectTeamPreservingScriptMove(m, dst);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GARRISON_TEAM_INSTANTLY")
		{
			Team *passengers = resolveTeam(actStr(a, 0));
			Team *containers = resolveTeam(actStr(a, 1));
			if (passengers && containers)
			{
				std::vector<Object *> pList, cList;
				for (DLINK_ITERATOR<Object> it = passengers->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
							pList.push_back(m);
				for (DLINK_ITERATOR<Object> it = containers->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *c = it.cur())
						if (!c->isEffectivelyDead() && c->getContain())
							cList.push_back(c);
				size_t cIdx = 0;
				for (Object *pObj : pList)
				{
					while (cIdx < cList.size())
					{
						ContainModuleInterface *cm = cList[cIdx]->getContain();
						if (cm && cm->getContainCount() < cm->getContainMax())
						{
							instantContainObject(pObj, cList[cIdx]);
							break;
						}
						++cIdx;
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_ENTER_NAMED")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Object *target = resolveUnit(actStr(a, 1));
			if (t && target)
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiEnter(target, CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GARRISON_NEAREST_BUILDING")
		{
			Team *t = resolveTeam(actStr(a, 0));
			if (t && TheGameLogic)
			{
				Coord3D center = {0.0f, 0.0f, 0.0f};
				if (computeTeamCentroid(t, center))
				{
					Object *bestBldg = nullptr;
					Real bestD2 = 1.0e30f;
					for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					{
						if (!obj || obj->isEffectivelyDead() || !obj->isKindOf(KINDOF_STRUCTURE))
							continue;
						ContainModuleInterface *cm = obj->getContain();
						if (!cm || !cm->isGarrisonable() || cm->getContainCount() >= cm->getContainMax())
							continue;
						const Real dx = obj->getPosition()->x - center.x;
						const Real dy = obj->getPosition()->y - center.y;
						const Real d2 = dx * dx + dy * dy;
						if (d2 < bestD2)
						{
							bestD2 = d2;
							bestBldg = obj;
						}
					}
					if (bestBldg)
					{
						for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
							if (Object *m = it.cur())
								if (AIUpdateInterface *ai = m->getAIUpdateInterface())
									ai->aiEnter(bestBldg, CMD_FROM_SCRIPT);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "EXIT_SPECIFIC_BUILDING")
		{
			if (Object *bldg = resolveUnit(actStr(a, 0)))
				if (ContainModuleInterface *cm = bldg->getContain())
					cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_EXIT_ALL_BUILDINGS")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
				{
					if (!m || m->isEffectivelyDead())
						continue;
					if (ContainModuleInterface *ownCm = m->getContain())
						if (ownCm->getContainCount() > 0)
							ownCm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
					if (Object *container = m->getContainedBy())
					{
						if (ExitInterface *ex = container->getObjectExitInterface())
						{
							const ExitDoorType door = ex->reserveDoorForExit(m->getTemplate(), m);
							if (door != DOOR_NONE_AVAILABLE)
								ex->exitObjectViaDoor(m, door);
							else if (ContainModuleInterface *cm = container->getContain())
								cm->removeFromContain(m, TRUE);
						}
						else if (ContainModuleInterface *cm = container->getContain())
							cm->removeFromContain(m, TRUE);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_EXIT_ALL_BUILDINGS")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead())
						continue;
					if (ContainModuleInterface *cm = obj->getContain())
						if (cm->getContainCount() > 0 && (obj->getControllingPlayer() == p || cm->getApparentControllingPlayer(p) == p))
							cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_SET_ALL_UNITS_TO_FLEE")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != p || obj->isKindOf(KINDOF_STRUCTURE))
						continue;
					if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
					{
						Coord3D fleePos = *obj->getPosition();
						fleePos.x = (fleePos.x > 1500.0f) ? (fleePos.x + 1200.0f) : std::max(50.0f, fleePos.x - 1200.0f);
						if (TheTerrainLogic)
							fleePos.z = TheTerrainLogic->getGroundHeight(fleePos.x, fleePos.y);
						ai->aiMoveToPosition(&fleePos, CMD_FROM_SCRIPT);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_USE_COMMANDBUTTON_ABILITY_AT_WAYPOINT")
		{
			Object *u = resolveUnit(actStr(a, 0));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (u && wp)
			{
				Coord3D loc = *wp->getLocation();
				loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
				executeCommandButtonOnUnit(u, actStr(a, 1), nullptr, &loc);
				if (outWaitGoal)
				{
					*outWaitGoal = loc;
					return ActiveSeqRun::WAIT_ABILITY_FINISH;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_USE_COMMANDBUTTON_ABILITY_AT_WAYPOINT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (t && wp)
			{
				Coord3D loc = *wp->getLocation();
				loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						members.push_back(m);
				for (Object *m : members)
					executeCommandButtonOnUnit(m, actStr(a, 1), nullptr, &loc);
				if (outWaitGoal)
				{
					*outWaitGoal = loc;
					return ActiveSeqRun::WAIT_ABILITY_FINISH;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_PARTIAL_USE_COMMANDBUTTON")
		{
			// Parameter order in RA3 .map: p0 = REAL percent, p1 = TEAM, p2 = CommandButton
			const Real pct = std::max(0.0f, std::min(100.0f, actReal(a, 0, 100.0f)));
			Team *t = resolveTeam(actStr(a, 1));
			const AsciiString &cmd = actStr(a, 2);
			if (t && cmd.isNotEmpty() && pct > 0.0f)
			{
				std::vector<Object *> members;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
							members.push_back(m);
				const size_t wantCount = std::max<size_t>(1, static_cast<size_t>(std::ceil(members.size() * (pct / 100.0f))));
				for (size_t i = 0; i < members.size() && i < wantCount; ++i)
					executeCommandButtonOnUnit(members[i], cmd, nullptr, nullptr);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_SET_MONEY_CAP")
		{
			// IDA 0x584890 -> 0x843360: 0 disables cap; > 0 clamps player credits
			std::vector<Player *> players;
			resolveTargetPlayers(actStr(a, 0), players);
			const Int cap = std::max(0, actInt(a, 1, 0));
			for (Player *p : players)
			{
				if (!p)
					continue;
				st.playerMoneyCap[p->getPlayerIndex()] = cap;
				if (cap > 0 && p->getMoney() && p->getMoney()->countMoney() > static_cast<UnsignedInt>(cap))
					p->getMoney()->withdraw(p->getMoney()->countMoney() - static_cast<UnsignedInt>(cap), FALSE);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_DISABLE_BASE_CONSTRUCTION")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->setCanBuildBase(FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_ENABLE_BASE_CONSTRUCTION")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->setCanBuildBase(TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_DISABLE_UNIT_CONSTRUCTION")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->setCanBuildUnits(FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_ENABLE_UNIT_CONSTRUCTION")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->setCanBuildUnits(TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_DISABLE_FACTORIES")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const std::string tNorm = RA3Tutorial::normalizeName(actStr(a, 1).str());
			if (p && !tNorm.empty())
				st.disallowedBuildings[p->getPlayerIndex()].insert(tNorm);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TECHTREE_MODIFY_BUILDABILITY_OBJECT")
		{
			const std::string tNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
			const Int code = actInt(a, 1, 0); // 0=YES, 1=IGNORE_PREREQUISITES, 2=NO, 3=MP_ONLY
			const bool allow = (code == 0 || code == 1);
			if (!tNorm.empty() && ThePlayerList)
			{
				for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				{
					if (Player *p = ThePlayerList->getNthPlayer(i))
					{
						if (allow)
							st.disallowedBuildings[p->getPlayerIndex()].erase(tNorm);
						else
							st.disallowedBuildings[p->getPlayerIndex()].insert(tNorm);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_OVERRIDE_RELATION_TO_PLAYER")
		{
			Team *t = resolveTeam(actStr(a, 0));
			Player *p = resolvePlayer(actStr(a, 1));
			if (t && p && a->getNumParameters() >= 3)
				t->setOverridePlayerRelationship(p->getPlayerIndex(), parseScriptRelation(a->getParameter(2)));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_REMOVE_ALL_OVERRIDE_RELATIONS")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				t->removeOverrideTeamRelationship(TEAM_ID_INVALID);
				t->removeOverridePlayerRelationship(PLAYER_INDEX_INVALID);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_SET_SPECIAL_POWER_COUNTDOWN")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			const Int sec = std::max(0, actInt(a, 2, 0));
			if (p && sp && TheGameLogic)
			{
				const UnsignedInt targetFrame = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
				if (Object *book = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()))
					if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(book, sp))
						spm->setReadyFrame(targetFrame);
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p)
						if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, sp))
							spm->setReadyFrame(targetFrame);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_FIRE_SPECIAL_POWER_AT_WAYPOINT")
		{
			Object *u = resolveUnit(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
			if (u && sp && wp)
			{
				if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, sp))
				{
					Coord3D loc = *wp->getLocation();
					loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
					spm->setReadyFrame(0);
					spm->doSpecialPowerAtLocation(&loc, u->getOrientation(), 0);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "FIRE_SPECIAL_POWER_ON_TEAM")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			Team *targetTeam = resolveTeam(actStr(a, 2));
			if (p && sp && targetTeam && TheGameLogic)
			{
				Object *targetObj = nullptr;
				for (DLINK_ITERATOR<Object> it = targetTeam->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
						{
							targetObj = m;
							break;
						}
				if (targetObj)
				{
					Object *book = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook());
					RA3SpecialPowerModule *spm = book ? RA3ObjectExtension::specialPowerModule(book, sp) : nullptr;
					if (!spm)
					{
						for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
							if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p && (spm = RA3ObjectExtension::specialPowerModule(obj, sp)) != nullptr)
								break;
					}
					if (spm)
					{
						spm->setReadyFrame(0);
						spm->doSpecialPowerAtObject(targetObj, 0);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE_BY_PLAYER" || sym == "SKIRMISH_FIRE_SPECIAL_POWER_AT_MOST_COST")
		{
			Player *caster = resolvePlayer(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			if (caster && sp && TheGameLogic)
			{
				Object *targetObj = nullptr;
				if (sym == "FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE_BY_PLAYER")
				{
					Team *fromTeam = resolveTeam(actStr(a, 3));
					Coord3D anchor = {0.0f, 0.0f, 0.0f};
					const bool hasAnchor = computeTeamCentroid(fromTeam, anchor);
					targetObj = findNearestMatchingObject(hasAnchor ? &anchor : nullptr, actStr(a, 2), resolvePlayer(actStr(a, 4)));
				}
				else
				{
					Int bestCost = -1;
					for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					{
						if (!obj || obj->isEffectivelyDead() || obj->isKindOf(KINDOF_INERT) || caster->getRelationship(obj->getTeam()) != ENEMIES)
							continue;
						const Int cost = obj->getTemplate() ? obj->getTemplate()->calcCostToBuild(caster) : 0;
						if (cost > bestCost)
						{
							bestCost = cost;
							targetObj = obj;
						}
					}
				}
				if (targetObj)
				{
					Object *book = TheGameLogic->findObjectByID(RA3Player::of(caster)->getRA3SpellBook());
					RA3SpecialPowerModule *spm = book ? RA3ObjectExtension::specialPowerModule(book, sp) : nullptr;
					if (!spm)
					{
						for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
							if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == caster && (spm = RA3ObjectExtension::specialPowerModule(obj, sp)) != nullptr)
								break;
					}
					if (spm)
					{
						Coord3D loc = effectiveObjectPosition(targetObj);
						spm->setReadyFrame(0);
						spm->doSpecialPowerAtLocation(&loc, 0.0f, 0);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_UNIT_TYPE_SPECIAL_POWER_IGNORE_REQUIREMENTS")
		{
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 0).str());
			Player *p = resolvePlayer(actStr(a, 2));
			if (sp && p && actBool(a, 3, TRUE))
			{
				if (sp->getRequiredPlayerTech() && RA3Player::techManagerOf(p))
					RA3Player::techManagerOf(p)->grantTech(sp->getRequiredPlayerTech());
				st.specialPowerAvail[p->getPlayerIndex()][RA3Tutorial::normalizeName(sp->getName().str())] = POWER_AVAIL_AVAILABLE;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_ALLOW_AI_AUTOACQUIRE")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				setStanceOnObject(u, actBool(a, 1, TRUE) ? RA3AIUpdateInterface::RA3_STANCE_GUARD : RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_ALLOW_AI_AUTOACQUIRE")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const Int stance = actBool(a, 1, TRUE) ? RA3AIUpdateInterface::RA3_STANCE_GUARD : RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE;
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					setStanceOnObject(it.cur(), stance);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_ALLOW_AI_AUTOACQUIRE")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (p && TheGameLogic)
			{
				const Int stance = actBool(a, 1, TRUE) ? RA3AIUpdateInterface::RA3_STANCE_GUARD : RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p)
						setStanceOnObject(obj, stance);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_AI_TRANSFER")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Bool rec = actBool(a, 1);
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
					ai->setIsRecruitable(rec);
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(u->getControllingPlayer()))
						ra3ai->transferUnit(u, rec);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_AI_TRANSFER")
		{
			const Bool rec = actBool(a, 1);
			std::vector<Object *> members;
			if (collectActionTeamMembers(actStr(a, 0), members))
			{
				for (Object *m : members)
				{
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->setIsRecruitable(rec);
					if (RA3AI::campaignSkirmishAINew())
					{
						if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(m->getControllingPlayer()))
							ra3ai->transferUnit(m, rec);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_TRANSFER_ALL")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const Bool rec = actBool(a, 1, TRUE);
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj && !obj->isEffectivelyDead() && obj->getControllingPlayer() == p)
						if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
							ai->setIsRecruitable(rec);
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						ra3ai->transferAll(rec, /*alsoStart=*/FALSE);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_START")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
			{
				st.skirmishAIActivePlayers.insert(p->getPlayerIndex());
				st.aiMakeBasePlayers.insert(p->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						ra3ai->startSkirmishAI();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_CREATE_RADAR_EVENT")
		{
			if (TheRadar)
			{
				Team *t = resolveTeam(actStr(a, 0));
				Coord3D center = {0.0f, 0.0f, 0.0f};
				if (computeTeamCentroid(t, center))
					TheRadar->createEvent(&center, mapRA3RadarEventType(actInt(a, 1, 0)));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_REVEAL_ALL")
		{
			if (ThePartitionManager)
			{
				std::vector<Player *> targets;
				resolveTargetPlayers(actStr(a, 0), targets);
				for (Player *p : targets)
					if (p)
						ThePartitionManager->revealMapForPlayer(p->getPlayerIndex());
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_REVEAL_AT_WAYPOINT")
		{
			if (ThePartitionManager && TheTerrainLogic)
			{
				Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 0));
				const Real radius = actReal(a, 1, 200.0f);
				std::vector<Player *> targets;
				resolveTargetPlayers(actStr(a, 2), targets);
				PlayerMaskType mask = 0;
				for (Player *p : targets)
					if (p)
						mask |= p->getPlayerMask();
				if (wp && mask != 0 && radius > 0.0f)
					ThePartitionManager->doShroudReveal(wp->getLocation()->x, wp->getLocation()->y, radius, mask);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_REVEAL_PERMANENTLY_IN_TRIGGER")
		{
			if (ThePartitionManager)
			{
				PolygonTrigger *trig = resolveTriggerArea(actStr(a, 0));
				std::vector<Player *> targets;
				resolveTargetPlayers(actStr(a, 1), targets);
				PlayerMaskType mask = 0;
				for (Player *p : targets)
					if (p)
						mask |= p->getPlayerMask();
				if (trig && trig->getNumPoints() > 0 && mask != 0)
				{
					Real minX = 1.0e30f, minY = 1.0e30f, maxX = -1.0e30f, maxY = -1.0e30f;
					for (Int i = 0; i < trig->getNumPoints(); ++i)
					{
						const ICoord3D *pt = trig->getPoint(i);
						if (!pt)
							continue;
						minX = std::min(minX, static_cast<Real>(pt->x));
						minY = std::min(minY, static_cast<Real>(pt->y));
						maxX = std::max(maxX, static_cast<Real>(pt->x));
						maxY = std::max(maxY, static_cast<Real>(pt->y));
					}
					const Real cx = 0.5f * (minX + maxX);
					const Real cy = 0.5f * (minY + maxY);
					const Real rad = std::max(100.0f, 0.5f * std::sqrt((maxX - minX) * (maxX - minX) + (maxY - minY) * (maxY - minY)));
					const std::string key = toLowerStr(actStr(a, 2).str());
					auto prev = st.namedReveals.find(key);
					if (prev != st.namedReveals.end())
					{
						ThePartitionManager->undoShroudReveal(prev->second.x, prev->second.y, prev->second.radius, prev->second.playerMask);
						st.namedReveals.erase(prev);
					}
					NamedShroudReveal rev{cx, cy, rad, mask};
					ThePartitionManager->doShroudReveal(rev.x, rev.y, rev.radius, rev.playerMask);
					if (!key.empty())
						st.namedReveals[key] = rev;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_SHROUD_SET_RESHROUD_TIME" || sym == "DISABLE_BORDER_SHROUD")
		{
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_CAMERA_MOVE_TO")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (TheTacticalView && (!p || p->isLocalPlayer()))
			{
				const AsciiString &targetName = actStr(a, 1);
				const Int ms = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
				const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f));
				const Real easeInMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
				const Real easeOutMs = std::max(0.0f, actReal(a, 5, 0.0f)) * 1000.0f;
				if (const NamedCamera *nc = findNamedCamera(targetName))
				{
					if (ms <= 50)
					{
						TheTacticalView->lookAt(&nc->lookAt);
						TheTacticalView->setAngle(nc->zoom);
						if (nc->pitch > 0.0f)
							TheTacticalView->setZoom(nc->pitch);
					}
					else
					{
						TheTacticalView->moveCameraTo(&nc->lookAt, ms, shutterMs, FALSE, easeInMs, easeOutMs);
					}
				}
				else if (TheTerrainLogic)
				{
					if (Waypoint *wp = TheTerrainLogic->getWaypointByName(targetName))
					{
						if (ms <= 50)
							TheTacticalView->lookAt(wp->getLocation());
						else
							TheTacticalView->moveCameraTo(wp->getLocation(), ms, shutterMs, FALSE, easeInMs, easeOutMs);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_CAMERA_MOVE_TO_NAMED")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (TheTacticalView && (!p || p->isLocalPlayer()))
			{
				if (Object *u = resolveUnit(actStr(a, 1)))
				{
					const Coord3D loc = effectiveObjectPosition(u);
					const Int ms = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
					const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f));
					const Real easeInMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
					const Real easeOutMs = std::max(0.0f, actReal(a, 5, 0.0f)) * 1000.0f;
					if (ms <= 50)
						TheTacticalView->lookAt(&loc);
					else
						TheTacticalView->moveCameraTo(&loc, ms, shutterMs, FALSE, easeInMs, easeOutMs);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CAMERA_FOLLOW_NAMED")
		{
			if (TheTacticalView)
			{
				if (Object *u = resolveUnit(actStr(a, 0)))
				{
					TheTacticalView->setCameraLock(u->getID());
					if (actBool(a, 1))
						TheTacticalView->snapToCameraLock();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CAMERA_STOP_FOLLOW" || sym == "CAMERA_STOP_TETHER_NAMED")
		{
			if (TheTacticalView)
				TheTacticalView->setCameraLock(INVALID_ID);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SETUP_CAMERA")
		{
			if (TheTacticalView && TheTerrainLogic)
			{
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 0)))
					TheTacticalView->lookAt(wp->getLocation());
				const Real zoom = actReal(a, 1, 1.0f);
				if (zoom > 0.0f)
					TheTacticalView->setZoom(zoom);
				TheTacticalView->setPitch(actReal(a, 2, 1.0f));
				if (Waypoint *faceWp = TheTerrainLogic->getWaypointByName(actStr(a, 3)))
					if (Waypoint *posWp = TheTerrainLogic->getWaypointByName(actStr(a, 0)))
						TheTacticalView->setAngle(std::atan2(faceWp->getLocation()->y - posWp->getLocation()->y,
						                                     faceWp->getLocation()->x - posWp->getLocation()->x));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "ROTATE_CAMERA")
		{
			if (TheTacticalView)
			{
				const Real rot = actReal(a, 0, 0.0f);
				const Int frames = std::max(1, static_cast<Int>(std::round(std::max(0.0f, actReal(a, 1, 0.0f)) * LOGICFRAMES_PER_SECOND)));
				TheTacticalView->rotateCamera(rot, frames, actReal(a, 2, 0.0f), actReal(a, 3, 0.0f));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PITCH_CAMERA")
		{
			if (TheTacticalView)
			{
				const Int ms = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 1, 0.0f)) * 1000.0f));
				if (ms <= 50)
					TheTacticalView->setPitch(actReal(a, 0, 1.0f));
				else
					TheTacticalView->pitchCamera(actReal(a, 0, 1.0f), ms, actReal(a, 2, 0.0f) * 1000.0f, actReal(a, 3, 0.0f) * 1000.0f);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SCREEN_SHAKE")
		{
			if (TheTacticalView)
			{
				const Coord3D pos = TheTacticalView->getPosition();
				const Int intensity = std::max(0, std::min(3, actInt(a, 0, 1)));
				TheTacticalView->shake(&pos, static_cast<View::CameraShakeType>(intensity));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_CAMERA_CLIP_DEPTH_MULTIPLIER" || sym == "CAMERA_BLOOM_EFFECT_BEGIN")
		{
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_ENABLE_RESUME_SYSTEM")
		{
			// IDA 0x556600: resumes dynamic music system
			RA3AudioSettings4::resumeDynamicSystem();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_STOP_MUSIC")
		{
			// IDA 0x556610: stops dynamic music system and current PathMusic stream
			RA3AudioSettings4::stopDynamicMusic();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_FADE_OUT_MUSIC")
		{
			// IDA 0x556620
			RA3AudioSettings4::fadeDynamicMusic(FALSE, actReal(a, 0, 1.0f));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_FADE_IN_MUSIC")
		{
			// IDA 0x556640
			RA3AudioSettings4::fadeDynamicMusic(TRUE, actReal(a, 0, 1.0f));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAY_SOUND_AS_IF_IT_WAS_AN_EVA_EVENT" || sym == "PLAY_SOUND_AS_AI_COCOMMANDER_DIALOG")
		{
			const AsciiString &evName = actStr(a, 0);
			if (evName.isNotEmpty() && st.disabledSoundEvents.count(toLowerStr(evName.str())) == 0)
			{
				notifyAudioPlayed(evName);
				RA3AudioSettings4::notifyEvaEventPlayed(evName.str(), nullptr);
				if (TheAudio)
				{
					AudioEventRTS ev(evName);
					ev.setIsLogicalAudio(TRUE);
					if (ThePlayerList && ThePlayerList->getLocalPlayer())
						ev.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
					TheAudio->addAudioEvent(&ev);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAY_SOUND_AS_IF_IT_WAS_AN_EVA_EVENT_WITH_SUBTITLE" || sym == "PLAY_SOUND_AS_AI_COCOMMANDER_DIALOG_WITH_SUBTITLE")
		{
			const AsciiString &evName = actStr(a, 0);
			const AsciiString &subKey = actStr(a, 1);
			const Real subSec = actReal(a, 2, 0.0f);
			if (evName.isNotEmpty() && st.disabledSoundEvents.count(toLowerStr(evName.str())) == 0)
			{
				notifyAudioPlayed(evName);
				RA3AudioSettings4::notifyEvaEventPlayed(evName.str(), nullptr);
				if (subKey.isNotEmpty())
				{
					// SettingsCommon.xml <UISubtitleDisplay HoldTime="20s">
					const UnsignedInt holdFrames = subSec > 0.0f
						? static_cast<UnsignedInt>(std::ceil(subSec * LOGICFRAMES_PER_SECOND))
						: static_cast<UnsignedInt>(20u * LOGICFRAMES_PER_SECOND);
					RA3Tutorial::showSubtitle(subKey.str(), holdFrames);
				}
				if (TheAudio)
				{
					AudioEventRTS ev(evName);
					ev.setIsLogicalAudio(TRUE);
					if (ThePlayerList && ThePlayerList->getLocalPlayer())
						ev.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
					TheAudio->addAudioEvent(&ev);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAY_SOUND_EFFECT_AT")
		{
			const AsciiString &evName = actStr(a, 0);
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
			if (evName.isNotEmpty() && st.disabledSoundEvents.count(toLowerStr(evName.str())) == 0)
			{
				notifyAudioPlayed(evName);
				if (TheAudio)
				{
					AudioEventRTS ev(evName);
					if (wp)
						ev.setPosition(wp->getLocation());
					TheAudio->addAudioEvent(&ev);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_PLAY_NAMED")
		{
			const AsciiString &evName = actStr(a, 0);
			Object *u = resolveUnit(actStr(a, 1));
			if (evName.isNotEmpty() && st.disabledSoundEvents.count(toLowerStr(evName.str())) == 0)
			{
				notifyAudioPlayed(evName);
				if (TheAudio)
				{
					AudioEventRTS ev(evName);
					if (u)
						ev.setObjectID(u->getID());
					TheAudio->addAudioEvent(&ev);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_DISABLE_TYPE")
		{
			if (actStr(a, 0).isNotEmpty())
				st.disabledSoundEvents.insert(toLowerStr(actStr(a, 0).str()));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_ENABLE_TYPE")
		{
			if (actStr(a, 0).isNotEmpty())
				st.disabledSoundEvents.erase(toLowerStr(actStr(a, 0).str()));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_ENABLE_ALL")
		{
			st.disabledSoundEvents.clear();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_AMBIENT_PAUSE" || sym == "SUSPEND_BACKGROUND_SOUNDS")
		{
			if (TheAudio)
				TheAudio->pauseAmbient(TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SOUND_AMBIENT_RESUME" || sym == "RESUME_BACKGROUND_SOUNDS")
		{
			if (TheAudio)
				TheAudio->pauseAmbient(FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MUSIC_SET_TRACK")
		{
			const AsciiString &track = actStr(a, 0);
			if (track.isNotEmpty())
			{
				if (!RA3Music::event(track.str()) && TheAudio)
				{
					AudioEventRTS ev(track);
					TheAudio->addAudioEvent(&ev);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "AUDIO_POP_MUSIC")
		{
			RA3AudioSettings4::resumeDynamicSystem();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MOVIE_PLAY_FULLSCREEN")
		{
			const AsciiString &movie = actStr(a, 0);
			if (movie.isNotEmpty())
			{
				if (TheGlobalData && TheGlobalData->m_headless)
					RA3Tutorial::notifyMovieFinished(movie.str());
				else
					RA3Tutorial::playRadarMovie(movie.str());
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CALL_SUBROUTINE")
		{
			if (scopeOn())
			{
				callSubroutine(actStr(a, 0));
				return ActiveSeqRun::WAIT_NONE;
			}
			if (st.subroutineDepth < 16)
			{
				Player *subOwner = nullptr;
				RA3Script *sub = findScriptByNameAllSides(actStr(a, 0), &subOwner);
				if (sub && sub->isActive() && scriptMatchesDifficulty(sub))
				{
					Player *savedSide = st.currentSidePlayer;
					if (subOwner)
						st.currentSidePlayer = subOwner;
					++st.subroutineDepth;
					if (sub->getOrCondition() == nullptr || evaluateScriptOrConditions(sub))
					{
						if (RA3CampaignData5::campaignMissionR3On() && sub->isOneShot())
							sub->setActive(false);
						executeActionChainImmediate(sub->getAction());
					}
					else if (sub->getFalseAction() != nullptr)
					{
						if (RA3CampaignData5::campaignMissionR3On() && sub->isOneShot())
							sub->setActive(false);
						executeActionChainImmediate(sub->getFalseAction());
					}
					--st.subroutineDepth;
					st.currentSidePlayer = savedSide;
				}
				else if (!sub && RA3CampaignData5::campaignMissionR3On() && TheSidesList)
				{
					const std::string targetKey = normalizeScriptKey(actStr(a, 0));
					auto findGroupInTree = [&](RA3ScriptGroup *head, auto &&selfRef) -> RA3ScriptGroup *
					{
						for (RA3ScriptGroup *g = head; g; g = g->getNext())
						{
							if (normalizeScriptKey(g->getName()) == targetKey)
								return g;
							if (g->getFirstChildGroup())
								if (RA3ScriptGroup *found = selfRef(g->getFirstChildGroup(), selfRef))
									return found;
						}
						return nullptr;
					};
					RA3ScriptGroup *grp = nullptr;
					Player *grpOwner = nullptr;
					for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
					{
						SidesInfo *si = TheSidesList->getSideInfo(i);
						RA3ScriptList *sl = si ? sideScriptList(i) : nullptr;
						if (!sl)
							continue;
						if (RA3ScriptGroup *hit = findGroupInTree(sl->getScriptGroup(), findGroupInTree))
						{
							Player *sideP = resolvePlayer(si->getDict()->getAsciiString(TheKey_playerName));
							if (!sideP && ThePlayerList && i < ThePlayerList->getPlayerCount())
								sideP = ThePlayerList->getNthPlayer(i);
							if (sideP == st.currentSidePlayer || !grp)
							{
								grp = hit;
								grpOwner = sideP;
								if (sideP == st.currentSidePlayer)
									break;
							}
						}
					}
					if (grp && grp->isActive() && grp->isSubroutine())
					{
						Player *savedSide = st.currentSidePlayer;
						if (grpOwner)
							st.currentSidePlayer = grpOwner;
						++st.subroutineDepth;
						for (RA3Script *gs = grp->getScript(); gs; gs = gs->getNext())
						{
							if (!gs->isActive() || !scriptMatchesDifficulty(gs))
								continue;
							if (gs->getOrCondition() == nullptr || evaluateScriptOrConditions(gs))
							{
								if (gs->isOneShot())
									gs->setActive(false);
								executeActionChainImmediate(gs->getAction());
							}
							else if (gs->getFalseAction() != nullptr)
							{
								if (gs->isOneShot())
									gs->setActive(false);
								executeActionChainImmediate(gs->getFalseAction());
							}
						}
						--st.subroutineDepth;
						st.currentSidePlayer = savedSide;
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_EXECUTE_SEQUENTIAL_SCRIPT")
		{
			const AsciiString &unitName = actStr(a, 0);
			if (sequenceOn())
			{
				// 0x59A8E0
				const Object *obj = resolveUnit(unitName);
				const FoundScript found = findScoped(actStr(a, 1));
				if (obj && found.script)
				{
					SequentialScript run;
					run.script = found.script;
					run.owner = found.owner;
					run.objectID = obj->getID();
					appendSequence(run);
				}
				return ActiveSeqRun::WAIT_NONE;
			}
			Player *subOwner = nullptr;
			RA3Script *seq = findScriptByNameAllSides(actStr(a, 1), &subOwner);
			if (seq && seq->getAction() != nullptr)
			{
				ActiveSeqRun run;
				run.script = seq;
				run.sidePlayer = subOwner ? subOwner : st.currentSidePlayer;
				run.unitName = (unitName.compareNoCase("<This Object>") == 0 && st.currentSeqUnitName.isNotEmpty())
					? st.currentSeqUnitName : unitName;
				run.nextAction = seq->getAction();
				advanceSequentialRun(run);
				if (run.nextAction != nullptr || run.waitKind != ActiveSeqRun::WAIT_NONE)
					st.activeSeqRuns.push_back(run);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_STOP_SEQUENTIAL_SCRIPT")
		{
			if (sequenceOn())
			{
				if (const Object *obj = resolveUnit(actStr(a, 0)))
				{
					SequentialScript target;
					target.objectID = obj->getID();
					stopSequences(target);
				}
				return ActiveSeqRun::WAIT_NONE;
			}
			const std::string wantKey = normalizeScriptKey(actStr(a, 0));
			for (size_t i = st.activeSeqRuns.size(); i-- > 0;)
				if (normalizeScriptKey(st.activeSeqRuns[i].unitName) == wantKey)
					st.activeSeqRuns.erase(st.activeSeqRuns.begin() + static_cast<ptrdiff_t>(i));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_EXECUTE_SEQUENTIAL_SCRIPT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			if (sequenceOn())
			{
				// 0x59A9C0
				const FoundScript found = findScoped(actStr(a, 1));
				if (t && found.script)
				{
					idleTeam(t);
					SequentialScript run;
					run.script = found.script;
					run.owner = found.owner;
					run.teamID = t->getID();
					appendSequence(run);
				}
				return ActiveSeqRun::WAIT_NONE;
			}
			Player *subOwner = nullptr;
			RA3Script *seq = findScriptByNameAllSides(actStr(a, 1), &subOwner);
			if (t && seq && seq->getAction() != nullptr)
			{
				ActiveSeqRun run;
				run.script = seq;
				run.sidePlayer = subOwner ? subOwner : st.currentSidePlayer;
				run.unitName = actStr(a, 0);
				run.team = t;
				run.nextAction = seq->getAction();
				advanceSequentialRun(run);
				if (run.nextAction != nullptr || run.waitKind != ActiveSeqRun::WAIT_NONE)
					st.activeSeqRuns.push_back(run);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_STOP_SEQUENTIAL_SCRIPT")
		{
			Team *t = resolveTeam(actStr(a, 0));
			if (sequenceOn())
			{
				if (t)
				{
					SequentialScript target;
					target.teamID = t->getID();
					stopSequences(target);
				}
				return ActiveSeqRun::WAIT_NONE;
			}
			const std::string wantKey = normalizeScriptKey(actStr(a, 0));
			for (size_t i = st.activeSeqRuns.size(); i-- > 0;)
			{
				if ((t && st.activeSeqRuns[i].team == t) || normalizeScriptKey(st.activeSeqRuns[i].unitName) == wantKey)
					st.activeSeqRuns.erase(st.activeSeqRuns.begin() + static_cast<ptrdiff_t>(i));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "INCREMENT_COUNTER")
		{
			// Parameter order in RA3 .map: p0 = INT delta, p1 = COUNTER name
			const Int delta = actInt(a, 0, 1);
			st.counters[variableKey(actStr(a, 1))].value += delta;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "DECREMENT_COUNTER")
		{
			// Parameter order in RA3 .map: p0 = INT delta, p1 = COUNTER name
			const Int delta = actInt(a, 0, 1);
			st.counters[variableKey(actStr(a, 1))].value -= delta;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_COUNTER_TO_COUNTER")
		{
			const Int value = counterValue(actStr(a, 1));
			st.counters[variableKey(actStr(a, 0))].value = value;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "COUNTER_MATH_VALUE")
		{
			const Int op = actInt(a, 1, 0);
			const Int val = actInt(a, 2, 0);
			Int &dstVal = st.counters[variableKey(actStr(a, 0))].value;
			switch (op)
			{
				case 0: dstVal += val; break;
				case 1: dstVal -= val; break;
				case 2: dstVal *= val; break;
				case 3: if (val != 0) dstVal /= val; break;
				case 4: dstVal = val; break;
				default: dstVal += val; break;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_RANDOM_COUNTER")
		{
			ScriptCounter &counter = st.counters[variableKey(actStr(a, 0))];
			counter.value = randomBetween(actInt(a, 1, 0), actInt(a, 2, 0));
			counter.seconds = FALSE;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_RANDOM_TIMER")
		{
			startTimer(actStr(a, 0), randomBetween(actInt(a, 1, 0), actInt(a, 2, 0)), FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_RANDOM_MSEC_TIMER")
		{
			// 0x58B390: a whole number of seconds
			const Int lo = static_cast<Int>(actReal(a, 1, 0.0f));
			const Int hi = static_cast<Int>(actReal(a, 2, 0.0f));
			if (scopeOn())
				startTimer(actStr(a, 0), secondsToFrames(static_cast<Real>(randomBetween(lo, hi))), TRUE);
			else
				startTimer(actStr(a, 0), randomBetween(secondsToFrames(actReal(a, 1, 0.0f)), secondsToFrames(actReal(a, 2, 0.0f))), TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "STOP_TIMER")
		{
			st.counters[timerKey(actStr(a, 0))].running = FALSE;		// 0x58B510
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "RESTART_TIMER")
		{
			// 0x58B540: goes on with what was left of it
			ScriptCounter &counter = st.counters[timerKey(actStr(a, 0))];
			if (!scopeOn())
				counter.value = counter.duration;
			if (counter.value > 0 || !scopeOn())
				counter.running = TRUE;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SUB_FROM_MSEC_TIMER")
		{
			// Parameter order in RA3 .map: p0 = REAL seconds, p1 = COUNTER timer
			st.counters[timerKey(actStr(a, 1))].value += secondsToFrames(-actReal(a, 0, 0.0f));		// 0x58B580
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sequenceOn() && (sym == "UNIT_IDLE_FOR_FRAMECOUNT" || sym == "UNIT_IDLE_FOR_SECONDS"))
		{
			// 0x590DE0
			Object *u = resolveUnit(actStr(a, 0));
			AIUpdateInterface *ai = u ? u->getAIUpdateInterface() : nullptr;
			if (ai)
			{
				ai->aiIdle(CMD_FROM_SCRIPT);
				SequentialScript target;
				target.objectID = u->getID();
				setSequenceTimer(target, sym == "UNIT_IDLE_FOR_SECONDS" ? actInt(a, 1, 0) * LOGICFRAMES_PER_SECOND : actInt(a, 1, 0));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sequenceOn() && (sym == "TEAM_IDLE_FOR_FRAMECOUNT" || sym == "TEAM_IDLE_FOR_SECONDS"))
		{
			// 0x57BC30
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				idleTeam(t);
				SequentialScript target;
				target.teamID = t->getID();
				setSequenceTimer(target, sym == "TEAM_IDLE_FOR_SECONDS" ? actInt(a, 1, 0) * LOGICFRAMES_PER_SECOND : actInt(a, 1, 0));
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_DAMAGE")
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				DamageInfo di;
				di.in.m_damageType = DAMAGE_UNRESISTABLE;
				di.in.m_deathType = DEATH_NORMAL;
				di.in.m_sourceID = INVALID_ID;
				di.in.m_amount = std::max(0.0f, actReal(a, 1, 0.0f));
				u->attemptDamage(&di);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_REMOVE_UPGRADE")
		{
			const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(actStr(a, 0).str());
			Object *u = resolveUnit(actStr(a, 1));
			if (!ut && !u)
			{
				ut = resolveUpgradeTemplate(actStr(a, 1).str());
				u = resolveUnit(actStr(a, 0));
			}
			if (ut && u)
				RA3ObjectExtension::removeUpgrade(u, ut);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_UPGRADE")
		{
			Team *t = resolveTeam(actStr(a, 0));
			const RA3UpgradeTemplate *ut = resolveUpgradeTemplate(actStr(a, 1).str());
			if (t && ut)
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (!m->isEffectivelyDead())
							RA3ObjectExtension::giveUpgrade(m, ut);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_SET_MODELCONDITION_FOR_DURATION")
		{
			applyModelConditionToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actReal(a, 2, 1.0f), TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_SET_MODELCONDITION_FOR_DURATION")
		{
			if (Team *t = resolveTeam(actStr(a, 0)))
			{
				const AsciiString &condStr = actStr(a, 1);
				const Real dur = actReal(a, 2, 1.0f);
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					applyModelConditionToObject(it.cur(), condStr, dur, TRUE);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "ATTACK_MOVE_NAMED_UNIT_TO")
		{
			Object *u = resolveUnit(actStr(a, 0));
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
			if (u && wp)
			{
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				{
					leaveForOwnOrder(u, TRUE);		// 0x58D700
					ai->aiAttackMoveToPosition(wp->getLocation(), NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
					if (outWaitGoal)
					{
						*outWaitGoal = *wp->getLocation();
						return ActiveSeqRun::WAIT_MOVE_FINISH;
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_ATTACK_AREA")
		{
			Object *u = resolveUnit(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			if (u && trig)
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				{
					leaveForOwnOrder(u, FALSE);		// 0x58E600
					ai->aiAttackArea(trig, CMD_FROM_SCRIPT);
				}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "TEAM_GUARD_FOR_SECONDS")
		{
			if (opsOn())
				teamIdle(a);		// 0x57BC30: there is no guarding in it
			else if (Team *t = resolveTeam(actStr(a, 0)))
			{
				for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
					if (Object *m = it.cur())
						if (AIUpdateInterface *ai = m->getAIUpdateInterface())
							ai->aiGuardPosition(m->getPosition(), GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			}
			const Int frames = static_cast<Int>(std::ceil(std::max(0.0f, actReal(a, 1, 0.0f)) * LOGICFRAMES_PER_SECOND));
			if (outWaitGoal && frames > 0)
			{
				outWaitGoal->x = static_cast<Real>(frames);
				return ActiveSeqRun::WAIT_IDLE_FRAMES;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_SET_BASE_POWER")
		{
			// IDA 0x585BD0: sets base power delta in kilowatts on player's Energy
			std::vector<Player *> players;
			resolveTargetPlayers(actStr(a, 0), players);
			const Int newBase = actInt(a, 1, 0);
			for (Player *p : players)
			{
				if (!p || !p->getEnergy())
					continue;
				const Int pIdx = p->getPlayerIndex();
				const Int prevBase = st.playerBasePower[pIdx];
				if (prevBase != 0)
					p->getEnergy()->adjustPower(prevBase, FALSE);
				if (newBase != 0)
					p->getEnergy()->adjustPower(newBase, TRUE);
				st.playerBasePower[pIdx] = newBase;
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_TOGGLE_RESOURCE_SHARING")
		{
			// IDA 0x585F30: toggles 0x841590 co-op harvester income splitting (Phase 1C m_ra3ShareResources)
			std::vector<Player *> players;
			resolveTargetPlayers(actStr(a, 0), players);
			const Bool share = actBool(a, 1);
			for (Player *p : players)
				if (p)
					RA3Player::of(p)->setRA3ShareResources(share);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "NAMED_SET_SPECIAL_POWER_COUNTDOWN")
		{
			Object *u = resolveUnit(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			const Int sec = std::max(0, actInt(a, 2, 0));
			if (u && sp)
				if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, sp))
					spm->setReadyFrame(now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_MISSION_HOT_SPOT_ACTIVENESS")
		{
			RA3Tutorial::setHotSpotActiveness(actStr(a, 0).str(), actBool(a, 1) != FALSE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MARK_MISSION_OBJECTIVE_COMPLETED")
		{
			const bool emitPopup = TheGameLogic && TheGameLogic->getFrame() > 3;
			RA3Tutorial::setObjectiveStatus(actStr(a, 0).str(), RA3Tutorial::OBJECTIVE_COMPLETED, emitPopup);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CREATE_REINFORCEMENT_TEAM")
		{
			if (TheTerrainLogic)
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
					spawnReinforcementTeamAt(actStr(a, 0), *wp->getLocation());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "CREATE_REINFORCEMENT_TEAM_AT_UNIT_POSITION")
		{
			if (opsOn())
			{
				if (const Object *at = unitOrRemains(actStr(a, 1)))
					spawnReinforcementTeamAt(actStr(a, 0), *at->getPosition(), at->isKindOf(KINDOF_STRUCTURE));
			}
			else if (Object *u = resolveUnit(actStr(a, 1)))
				spawnReinforcementTeamAt(actStr(a, 0), effectiveObjectPosition(u));
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "REDALERT_DISABLE_THREAT_LEVEL_BONUS")
		{
			std::vector<Player *> players;
			resolveTargetPlayers(actStr(a, 0), players);
			for (Player *p : players)
				if (p)
					st.threatBonusDisabledPlayers.insert(p->getPlayerIndex());
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_ALLOWED_TOBE_COOPAI")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
			{
				const Bool allow = actBool(a, 1);
				if (allow)
					st.coopAllowedPlayers.insert(p->getPlayerIndex());
				else
					st.coopAllowedPlayers.erase(p->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						ra3ai->setCoopAllowed(allow);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_SET_ENEMY_PLAYER_PRIORITY")
		{
			Player *aiP = resolvePlayer(actStr(a, 0));
			Player *enemyP = resolvePlayer(actStr(a, 1));
			const Int prio = actInt(a, 2, 0);
			if (aiP && enemyP)
			{
				st.aiEnemyPriorities[aiP->getPlayerIndex()][enemyP->getPlayerIndex()] = prio;
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
						ra3ai->setEnemyPriority(enemyP->getPlayerIndex(), prio);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MAP_UNDO_REVEAL_PERMANENTLY_IN_TRIGGER")
		{
			if (ThePartitionManager)
			{
				const std::string key = toLowerStr(actStr(a, 0).str());
				auto it = st.namedReveals.find(key);
				if (it != st.namedReveals.end() && it->second.area.isNotEmpty())
				{
					lookAtArea(it->second, FALSE);
					st.namedReveals.erase(it);
				}
				else if (it != st.namedReveals.end())
				{
					ThePartitionManager->undoShroudReveal(it->second.x, it->second.y, it->second.radius, it->second.playerMask);
					st.namedReveals.erase(it);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_ENABLE_SPECIFIC_DYNAMIC_SYSTEM")
		{
			// IDA 0x56EA10 -> 0x5565F0: binds specific PathMusicGameDynamicStateSet and enables stepping
			RA3AudioSettings4::setDynamicStateSet(actStr(a, 0).str());
			RA3AudioSettings4::setDynamicSystemEnabled(TRUE);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_PLAYER_MONEY_TO_COUNTER")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			const std::string cKey = variableKey(actStr(a, 1));
			st.counters[cKey].value = (p && p->getMoney()) ? static_cast<Int>(p->getMoney()->countMoney()) : 0;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SET_PLAYER_KILLS_OF_TYPE_TO_COUNTER")
		{
			Player *killer = resolvePlayer(actStr(a, 0));
			const AsciiString &typeOrList = actStr(a, 1);
			const std::string cKey = variableKey(actStr(a, 2));
			Int count = 0;
			if (!killer && opsOn())		// 0x591D60
				return ActiveSeqRun::WAIT_NONE;
			if (killer && typeOrList.isNotEmpty())
			{
				auto it = st.killedTypesByPlayer.find(killer->getPlayerIndex());
				if (it != st.killedTypesByPlayer.end())
				{
					if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
					{
						auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
						if (lIt != st.objectLists.end())
							for (const std::string &entry : lIt->second)
							{
								auto cIt = it->second.find(entry);
								if (cIt != it->second.end())
									count += cIt->second;
							}
					}
					else
					{
						auto cIt = it->second.find(RA3Tutorial::normalizeName(typeOrList.str()));
						if (cIt != it->second.end())
							count = cIt->second;
					}
				}
			}
			st.counters[cKey].value = count;
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SHOW_MISSION_OBJECTIVE")
		{
			// Retail ScriptOp403 (0x00559E60): only transitions Hidden (0) -> Active (1)
			const AsciiString &oid = actStr(a, 0);
			bool shouldShow = true;
			for (const RA3Tutorial::Objective &ob : RA3Tutorial::state().objectives)
			{
				if (_stricmp(ob.id.c_str(), oid.str()) == 0 && ob.status != RA3Tutorial::OBJECTIVE_HIDDEN)
				{
					shouldShow = false;
					break;
				}
			}
			if (shouldShow)
			{
				const bool emitPopup = TheGameLogic && TheGameLogic->getFrame() > 3;
				RA3Tutorial::setObjectiveStatus(oid.str(), RA3Tutorial::OBJECTIVE_ACTIVE, emitPopup);
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MARK_MISSION_OBJECTIVE_NOT_COMPLETED")
		{
			// Retail ScriptOp408 (0x00559F60): reverts Completed (2) -> Active (1)
			const AsciiString &oid = actStr(a, 0);
			for (const RA3Tutorial::Objective &ob : RA3Tutorial::state().objectives)
			{
				if (_stricmp(ob.id.c_str(), oid.str()) == 0 && ob.status == RA3Tutorial::OBJECTIVE_COMPLETED)
				{
					RA3Tutorial::setObjectiveStatus(oid.str(), RA3Tutorial::OBJECTIVE_ACTIVE, false);
					break;
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "ENABLE_COUNTDOWN_TIMER_DISPLAY")
		{
			RA3Tutorial::setCountdownTimerDisplayEnabled(true);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "DISABLE_COUNTDOWN_TIMER_DISPLAY")
		{
			RA3Tutorial::setCountdownTimerDisplayEnabled(false);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "FLASH_JOYPAD_COMMANDBAR_BUTTON" || sym == "FLASH_JOYPAD_HUD_FIXED_ELEMENT"
		    || sym == "DISABLE_JOYPAD_COMMANDBAR_BUTTON" || sym == "CAMPAIGN_CREATE_AUTO_SAVE"
		    || sym == "OPTIONS_SET_OCCLUSION_MODE")
		{
			// Joypad UI elements are Xbox 360 controller prompts (no-op on PC UI); autosave/occlusion non-fatal checkpoints.
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_KILL")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
				p->killPlayer();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "UNIT_GUARD_AREA")
		{
			Object *u = resolveUnit(actStr(a, 0));
			PolygonTrigger *trig = resolveTriggerArea(actStr(a, 1));
			if (u && trig)
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
					ai->aiGuardArea(trig, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_TOGGLE_SKIRMISH_AI")
		{
			if (Player *p = resolvePlayer(actStr(a, 0)))
			{
				const Bool enable = actBool(a, 1);
				if (enable)
					st.skirmishAIActivePlayers.insert(p->getPlayerIndex());
				else
					st.skirmishAIActivePlayers.erase(p->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						ra3ai->setSkirmishAIPaused(!enable);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_CLEAR_ENEMY_PLAYER_PRIORITY")
		{
			Player *aiP = resolvePlayer(actStr(a, 0));
			Player *enemyP = resolvePlayer(actStr(a, 1));
			if (aiP && enemyP)
			{
				st.aiEnemyPriorities[aiP->getPlayerIndex()].erase(enemyP->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
						ra3ai->clearEnemyPriority(enemyP->getPlayerIndex());
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_SET_ALL_ENEMY_PLAYERS_PRIORITIES")
		{
			Player *aiP = resolvePlayer(actStr(a, 0));
			const Int prio = actInt(a, 1, 0);
			if (aiP && ThePlayerList)
			{
				for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
					if (Player *other = ThePlayerList->getNthPlayer(i))
						if (other != aiP && aiP->getRelationship(other->getDefaultTeam()) == ENEMIES)
							st.aiEnemyPriorities[aiP->getPlayerIndex()][other->getPlayerIndex()] = prio;
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
						ra3ai->setAllEnemyPriorities(prio);
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_CLEAR_ALL_ENEMY_PLAYERS_PRIORITIES")
		{
			if (Player *aiP = resolvePlayer(actStr(a, 0)))
			{
				st.aiEnemyPriorities.erase(aiP->getPlayerIndex());
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
						ra3ai->clearAllEnemyPriorities();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_USE_AUTOMATIC_ENEMY_PLAYER_PRIORITY_SCHEME")
		{
			if (Player *aiP = resolvePlayer(actStr(a, 0)))
			{
				st.aiPrioritySchemes[aiP->getPlayerIndex()] = actStr(a, 1).str();
				if (RA3AI::campaignSkirmishAINew())
				{
					if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
					{
						const Int mode = RA3AI::enemyPrioNew() ? RA3AIPlayer::ra3EnemyModeOf(actStr(a, 1).str()) : -1;
						if (mode >= 0 || !RA3AI::enemyPrioNew())	// (583EA0: an unknown scheme changes nothing)
							ra3ai->useAutomaticEnemyPriorityScheme(mode);
					}
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_CONSIDER_ENEMY_WHEN_BUILDING" || sym == "SKIRMISH_AI_DONT_CONSIDER_ENEMY_WHEN_BUILDING")
		{
			if (RA3AI::campaignSkirmishAINew())
			{
				Player *aiP = resolvePlayer(actStr(a, 0));
				Player *enemyP = resolvePlayer(actStr(a, 1));
				if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(aiP))
					if (enemyP)
						ra3ai->setConsiderEnemyWhenBuilding(enemyP->getPlayerIndex(), sym == "SKIRMISH_AI_CONSIDER_ENEMY_WHEN_BUILDING");
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "SKIRMISH_AI_CONSIDER_ALL_ENEMIES_WHEN_BUILDING")
		{
			if (RA3AI::campaignSkirmishAINew())
			{
				if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
					ra3ai->considerAllEnemiesWhenBuilding();
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_AI_CHANGEBASEBUILDER" || sym == "PLAYER_AI_CHANGEUNITBUILDER"
		    || sym == "PLAYER_AI_CHANGETEAMBUILDER" || sym == "PLAYER_AI_CHANGE_ECONOMY_MANAGER"
		    || sym == "PLAYER_AI_CHANGESCIENCEUPGRADER" || sym == "PLAYER_AI_CHANGEUNITUPGRADER"
		    || sym == "PLAYER_AI_CHANGEWALLBUILDER" || sym == "PLAYER_AI_CHANGETACTICAL")
		{
			if (RA3AI::campaignSkirmishAINew())
			{
				if (RA3AIPlayer *ra3ai = RA3AIPlayer::of(resolvePlayer(actStr(a, 0))))
				{
					Int mgr = -1;
					if (sym == "PLAYER_AI_CHANGEBASEBUILDER") mgr = RA3AIPlayer::MGR_BASE_BUILDER;
					else if (sym == "PLAYER_AI_CHANGE_ECONOMY_MANAGER") mgr = RA3AIPlayer::MGR_ECONOMY_BUILDER;
					else if (sym == "PLAYER_AI_CHANGEUNITUPGRADER") mgr = RA3AIPlayer::MGR_UNIT_UPGRADER;
					else if (sym == "PLAYER_AI_CHANGESCIENCEUPGRADER") mgr = RA3AIPlayer::MGR_SCIENCE_UPGRADER;
					else if (sym == "PLAYER_AI_CHANGETACTICAL") mgr = RA3AIPlayer::MGR_TACTICAL;
					else if (sym == "PLAYER_AI_CHANGETEAMBUILDER") mgr = RA3AIPlayer::MGR_TEAM_BUILDER;
					else if (sym == "PLAYER_AI_CHANGEUNITBUILDER") mgr = RA3AIPlayer::MGR_UNIT_BUILDER;
					else if (sym == "PLAYER_AI_CHANGEWALLBUILDER") mgr = RA3AIPlayer::MGR_WALL_BUILDER;
					if (mgr >= 0)
						ra3ai->setManagerEnabled(mgr, actBool(a, 1, TRUE));
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PLAYER_CAMERA_TETHER_NAMED")
		{
			Player *p = resolvePlayer(actStr(a, 0));
			if (TheTacticalView && (!p || p->isLocalPlayer()))
			{
				if (Object *u = resolveUnit(actStr(a, 1)))
				{
					TheTacticalView->setCameraLock(u->getID());
					TheTacticalView->setSnapMode(View::LOCK_TETHER, actReal(a, 3, 0.0f));
					if (actBool(a, 2))
						TheTacticalView->snapToCameraLock();
				}
			}
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "PATH_MUSIC_ENABLE_DYNAMIC_SYSTEM")
		{
			// IDA 0x556630: enables default dynamic state system
			RA3AudioSettings4::enableDefaultDynamicSystem();
			return ActiveSeqRun::WAIT_NONE;
		}

		if (sym == "MUSIC_SET_VOLUME")
		{
			if (TheAudio)
			{
				const Real raw = actReal(a, 0, 100.0f);
				const Real vol = std::max(0.0f, std::min(1.0f, raw > 1.0f ? raw / 100.0f : raw));
				TheAudio->setVolume(vol, AudioAffect_Music);
			}
			return ActiveSeqRun::WAIT_NONE;
		}
	}

	if (st.loggedUnknownActions.insert(sym.str()).second)
	{
		fprintf(stderr, "[ra3scripts] unimplemented RA3 action: %s\n", sym.str());
		fflush(stderr);
	}
	return ActiveSeqRun::WAIT_NONE;
}
