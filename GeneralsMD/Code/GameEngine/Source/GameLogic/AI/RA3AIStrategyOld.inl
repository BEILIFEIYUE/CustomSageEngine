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

// RA3AIStrategyOld.inl -- the hunting tactic's order as CSE_RA3_AI_HUNT_OLD=1 and the other games give it. Included by RA3AIStrategy.cpp

/// a command 1.12 has not got (787500)
void RA3AIPlayer::oldHuntOrder( Object *unit, AIUpdateInterface *ai )
{
	if (mayOrder(unit, AICMD_HUNT, nullptr, unit->getPosition()))
		RA3Orders::aiHuntOld(ai, RA3Orders::ORIGIN_AI_PLAYER, CMD_FROM_AI);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** (rules 4, e16_ai; the coordinator 11-14) STAND-IN: how the original's AI keeps from ordering a unit again is not known
	* (round 32, with the AI players' scheduling). Ours ordered each idle member every period (15 frames) whatever it was
	* doing (a unit on GUARD is idle): the same guard to a ship guarding its place every second, the same attack move to a
	* Tank Bounty Hunter that could not move (a path asked for each time), Micro's stuck units ordered again in the frame
	* the strategy did. Now an order does not go when: the same order (type, object, point within 1) went to the unit this
	* frame already; it is the same guard to a unit guarding (AI_GUARD); the same order went within 4 periods of one after
	* which the unit did not move (20) (it waits 4 periods, then is ordered again); it is a move of any kind (move, attack
	* move, guard a place, enter, hunt) to a unit that cannot move (IMMOBILE; Red Alert 3's IMMOBILE /
	* IMMOBILE_ALLOW_ROTATE: a Tank Bounty Hunter in its hole). CSE_RA3_AI_REISSUE_OLD=1, or not rules 4: as before */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::mayOrder( const Object *unit, Int cmd, const Object *obj, const Coord3D *pos )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_REISSUE_OLD");
	const Bool old = v != nullptr && v[0] == '1';
	const Bool rules4 = CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::has(CustomSageRules::FEATURE_RA3_STATE_MACHINE);
	if (old || !rules4 || unit == nullptr)
		return TRUE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool moves = cmd == AICMD_MOVE_TO_POSITION || cmd == AICMD_ATTACKMOVE_TO_POSITION || cmd == AICMD_GUARD_POSITION ||
	                   cmd == AICMD_ENTER || cmd == AICMD_HUNT || cmd == AICMD_MOVE_TO_POSITION_AND_EVACUATE;
	if (moves)
	{
		static const Int immobile = RA3WeaponStatuses::statusIndex("IMMOBILE");
		static const Int allowRotate = RA3WeaponStatuses::statusIndex("IMMOBILE_ALLOW_ROTATE");
		if (unit->testStatus(OBJECT_STATUS_IMMOBILE) || (immobile >= 0 && RA3WeaponStatuses::isOn(unit, immobile)) ||
		    (allowRotate >= 0 && RA3WeaponStatuses::isOn(unit, allowRotate)))
		{
			PerfStats::count(PerfStats::CNT_AI_SKIP_IMMOBILE);
			return FALSE;
		}
	}
	const Coord3D at = pos ? *pos : (obj ? *obj->getPosition() : *unit->getPosition());
	const ObjectID objID = obj ? obj->getID() : INVALID_ID;
	auto it = m_lastOrder.find(unit->getID());
	if (it != m_lastOrder.end())
	{
		LastOrder &l = it->second;
		const Real dx = l.pos.x - at.x, dy = l.pos.y - at.y;
		if (l.cmd == cmd && l.obj == objID && dx * dx + dy * dy <= 1.0f)
		{
			if (l.frame == now)
			{
				PerfStats::count(PerfStats::CNT_AI_SKIP_SAME_FRAME);
				return FALSE;
			}
			const AIUpdateInterface *ai = unit->getAI();
			if (cmd == AICMD_GUARD_POSITION && ai && ai->getCurrentStateID() == AI_GUARD)
			{
				PerfStats::count(PerfStats::CNT_AI_SKIP_GUARD);
				return FALSE;
			}
			if (now < l.quietUntil)
			{
				PerfStats::count(PerfStats::CNT_AI_SKIP_BACKOFF);
				return FALSE;
			}
			const Real ux = unit->getPosition()->x - l.unitPos.x, uy = unit->getPosition()->y - l.unitPos.y;
			if (l.quietUntil <= l.frame && ux * ux + uy * uy < 20.0f * 20.0f)
			{
				l.quietUntil = now + 4 * LOGICFRAMES_PER_SECOND;
				PerfStats::count(PerfStats::CNT_AI_SKIP_BACKOFF);
				return FALSE;
			}
		}
	}
	LastOrder n;
	n.cmd = cmd;
	n.obj = objID;
	n.pos = at;
	n.frame = now;
	n.unitPos = *unit->getPosition();
	n.quietUntil = 0;
	m_lastOrder[unit->getID()] = n;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, e21_amove; the coordinator 11-14, round 31 T4 W3 (a)) the micro sends infantry in a fight into a building
	* near every 15 frames (aiEnter) until it is in, also to a unit already entering that building (15 AI_ENTER, the same
	* goal): a new path request each time (e20a, ai6v6 N0: an engineer and a conscript three times each); mayOrder's
	* criterion (the same order to a unit already doing it: as its guard rule) now keeps that enter back (MoveToGoalAndEnter,
	* 54, once built: the same). STAND-IN as mayOrder: how the original's AI keeps from ordering a unit again is not known
	* (round 32). CSE_RA3_AI_REENTER_OLD=1, or not rules 4: as before */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::alreadyEntering( const Object *unit, const Object *target ) const
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_REENTER_OLD");
	const Bool old = v != nullptr && v[0] == '1';
	const Bool rules4 = CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::has(CustomSageRules::FEATURE_RA3_STATE_MACHINE);
	if (old || !rules4 || unit == nullptr || target == nullptr)
		return FALSE;
	AIUpdateInterface *ai = const_cast<Object *>(unit)->getAI();
	if (ai == nullptr || ai->getCurrentStateID() != AI_ENTER || ai->getGoalObject() != target)
		return FALSE;
	PerfStats::count(PerfStats::CNT_AI_SKIP_REENTER);
	return TRUE;
}

void RA3AIPlayer::orderMember( Object *unit, size_t i, Bool started )
{
	const Operation &op = m_ops[i];
	const RA3AI::TacticDef &tac = m_personality->strategicStates[op.state]->tactics[op.tactic];
	AIUpdateInterface *ai = unit->getAI();
	if (!ai || tac.kind == RA3AI::TK_NULL || (RA3AI::campaignSkirmishAINew() && tac.kind == RA3AI::TK_SCRIPTED) || unit->getContainedBy())
		return;
	// (R8.8) out of the way of a shot, of an enemy's power, for now
	if (m_dodging.count(unit->getID()))
		return;
	// (R8.6) the transports and passengers on their way: updateLift's
	if ((op.lift == 1 || op.lift == 2) && std::find(op.lifted.begin(), op.lifted.end(), unit->getID()) != op.lifted.end())
		return;
	// CustomSageEngine (rules 4, E89 11-29, R42A-2; CSE_RA3_AI_MICRO_STATE_OLD) its team's micromanager orders it in its states 0 / 3 / 6 / 9
	// (ALPHA_STRIKE, CLEANUP, OPEN_TARGET, DEMOLISH_WALL: RA3AIMicro.cpp updateTeamMicro); the tactic leaves it alone then (the
	// original's tactics move a team only when its micromanager is at the goal or idle: 8AE8F0, E1)
	if (microStateNew())
	{
		const Int micro = teamMicroState(i, unit->getID());
		// CustomSageEngine (rules 4, E152 12-05, package 8B) and in COMBAT / SIEGE / GATHER once those give their orders (8AE8F0: the tactic
		// moves a team only when its micromanager is at the goal or idle)
		if (micro == 0 || micro == 3 || micro == 6 || micro == 9 || (micro == 2 && microCombatNew()) ||
			(micro == 4 && microSiegeNew()) || (micro == 5 && microGatherNew()))
			return;
	}
	// CustomSageEngine (rules 4, E132 12-01; CSE_RA3_AI_POWER_DRAWS_OLD) one carrying out a power its micromanager gave is left alone (STAND-IN for
	// the task table's 6 / 7: the micromanager's, not the tactic's)
	if (powerDriverNew() && RA3AI::usingPower(unit))
		return;
	Coord3D home;
	if (!baseCenter(home))
		home = *unit->getPosition();
	Object *target = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	const Coord3D &at = target ? *target->getPosition() : op.at;
	// (waiting for the team: between the base and the target, or at GatherWaypoint when specified)
	auto gather = [&]()
	{
		Coord3D place = home;
		Bool hasWp = FALSE;
		if (RA3AI::campaignSkirmishAINew() && !tac.gatherWaypoint.isEmpty() && TheTerrainLogic)
		{
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(tac.gatherWaypoint))
			{
				place = *wp->getLocation();
				hasWp = TRUE;
			}
		}
		if (!hasWp)
		{
			const Real dx = at.x - home.x, dy = at.y - home.y, d = sqrtf(dx * dx + dy * dy);
			if (d > GATHER_DISTANCE)
			{
				place.x += dx / d * GATHER_DISTANCE;
				place.y += dy / d * GATHER_DISTANCE;
			}
		}
		place.z = TheTerrainLogic->getGroundHeight(place.x, place.y);
		if (distance2(*unit->getPosition(), place) > 150.0f * 150.0f && mayOrder(unit, AICMD_MOVE_TO_POSITION, nullptr, &place))
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &place, CMD_FROM_AI);
	};
	// (near the target, fighting what comes: within Distance of it)
	auto guard = [&]()
	{
		Coord3D place = at;
		place.z = TheTerrainLogic->getGroundHeight(place.x, place.y);
		if (RA3Collect::on() && RA3Collect::isCrate(target))	// (8C5850, E1) a crate it fetches
		{
			if (mayOrder(unit, AICMD_MOVE_TO_POSITION, nullptr, &place) && RA3Collect::send(unit, target, CMD_FROM_AI))
				return;
		}
		if (distance2(*unit->getPosition(), place) > tac.distance * tac.distance)
		{
			if (mayOrder(unit, AICMD_ATTACKMOVE_TO_POSITION, nullptr, &place))
				RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &place, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		else if (mayOrder(unit, AICMD_GUARD_POSITION, nullptr, &place))
			RA3Orders::aiGuardPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &place, GUARDMODE_NORMAL, CMD_FROM_AI);
	};
	// (R8.7) an engineer's team, an expansion's, a garrison's: together first, then the engineers capture the target, the
	// expander goes there (updateExpansion: it unpacks by it), the infantry get in; the others guard it
	if (tac.kind == RA3AI::TK_ENGINEER || isExpansion(tac.kind) || tac.kind == RA3AI::TK_GARRISON_BUILDING)
	{
		if (!started)
			gather();
		else if (tac.kind == RA3AI::TK_ENGINEER && capturesIt(unit, target))
		{
			if (mayOrder(unit, AICMD_ENTER, target, nullptr))
				RA3Orders::aiEnter(ai, RA3Orders::ORIGIN_AI_PLAYER, target, CMD_FROM_AI);
		}
		else if (tac.kind == RA3AI::TK_GARRISON_BUILDING && target && target->getContain() &&
		         target->getContain()->isValidContainerFor(unit, TRUE))
		{
			if (mayOrder(unit, AICMD_ENTER, target, nullptr))
				RA3Orders::aiEnter(ai, RA3Orders::ORIGIN_AI_PLAYER, target, CMD_FROM_AI);
		}
		else if (isExpansion(tac.kind) && RA3AI::unpacksOf(unit->getTemplate()).building)
			;	// (updateExpansion's: its ability takes it there)
		else
			guard();
		return;
	}
	if (isAttack(tac.kind))
	{
		if (!started)
		{
			gather();
			return;
		}
		// there: the target itself (the units do not go for a building that does not fight back by themselves)
		const Real reach = ARRIVED + (target ? radiusOf(target) : 0.0f);
		// (rules 4, E89 11-29, R42A-2) CSE_RA3_AI_MICRO_STATE_OLD unset: not this; the team's micromanager's OPEN_TARGET attacks the
		// target once it is in a member's circle (its vision times EnemySearchDistanceVisionMultiplier: updateTeamMicro)
		if (!microStateNew() && target && distance2(*unit->getPosition(), at) <= reach * reach &&
		    unit->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
		{
			if (mayOrder(unit, AICMD_ATTACK_OBJECT, target, nullptr))
				RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_AI_PLAYER, target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		else
		{
			Coord3D go = at;
			go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
			if (mayOrder(unit, AICMD_ATTACKMOVE_TO_POSITION, nullptr, &go))
				RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		return;
	}
	switch (tac.kind)
	{
		case RA3AI::TK_STATIC_DEFENSE:
		case RA3AI::TK_SIMPLE_DEFENSE:
			// near the target (its own building, unit): within Distance of it
			guard();
			break;
		case RA3AI::TK_REACTIVE_DEFENSE:
		case RA3AI::TK_ROAMING_DEFENSE:
		{
			// the nearest enemy that can attack near its buildings; none: home
			const Real reactive = m_personality->view.real("ReactiveDefenseRadius", 1200.0f);
			const Object *best = nullptr;
			Real bestD = 0.0f;
			for (const Seen *t : m_threats)
			{
				const Seen &s = *t;
				if (s.nearBase <= reactive)
				{
					const Real d = distance2(*s.obj->getPosition(), *unit->getPosition());
					if (!best || d < bestD)
					{
						best = s.obj;
						bestD = d;
					}
				}
			}
			Coord3D go = best ? *best->getPosition() : home;
			go.z = TheTerrainLogic->getGroundHeight(go.x, go.y);
			if (mayOrder(unit, AICMD_ATTACKMOVE_TO_POSITION, nullptr, &go))
				RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &go, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			break;
		}
		case RA3AI::TK_HUNT:
			if (huntsAsOriginal())
				goHunting(unit);
			else
				oldHuntOrder(unit, ai);
			break;
		default:
			break;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateExpansion( size_t i )
{
	Operation &op = m_ops[i];
	const RA3AI::TacticDef &tac = m_personality->strategicStates[op.state]->tactics[op.tactic];
	const Object *node = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	if (!node)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	// (8C8790: each time the manager calls, every third frame, on whichever frames that is; ExactExpansion once a second)
	const Bool byTactics = tacticsAsOriginal();
	if (m_build && !(byTactics && tac.kind == RA3AI::TK_SIMPLE_EXPANSION) && now % LOGICFRAMES_PER_SECOND >= (byTactics ? 3u : 1u))
		return;
	const RA3AI::Personality &p = *m_personality;
	for (const Team &t : op.teams)
		for (ObjectID id : t.members)
		{
			Object *u = TheGameLogic->findObjectByID(id);
			if (!u)
				continue;
			const RA3AI::Unpacks &un = RA3AI::unpacksOf(u->getTemplate());
			if (!un.building || u->isDisabled() || RA3AI::usingPower(u) || !u->getAI())
				continue;
			RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(u, un.power);
			if (!spm || !spm->isReady())
				continue;
			// (rules 4, e19_exp) its ability's last failure at a place (no room there, or it got no nearer: lastFailedAt), not
			// seen yet: that place is not chosen for 60 s (STAND-IN, see findExpansionPlace)
			if (expandPlaceNew())
				if (const RA3SpecialAbilityUpdate *ab = RA3SpecialAbilityUpdate::replacingInto(u, un.building))
				{
					Coord3D failedAt;
					UnsignedInt failedFrame = 0;
					Int why = 0;
					UnsignedInt &seen = m_expandFailSeen[u->getID()];
					if (ab->lastFailedAt(failedAt, failedFrame, &why) && failedFrame > seen)
					{
						seen = failedFrame;
						if (reportFrames())
							say("%s: %s: an unpack failed at %.0f %.0f (%s): that place kept off 60 s",
							    TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), u->getTemplate()->getName().str(),
							    failedAt.x, failedAt.y, why ? "it got no nearer" : "no room");
						m_expandFailed.erase(std::remove_if(m_expandFailed.begin(), m_expandFailed.end(),
							[now](const ExpandFailed &f) { return now >= f.until; }), m_expandFailed.end());
						m_expandFailed.push_back({ failedAt, now + 60 * LOGICFRAMES_PER_SECOND });
					}
				}
			if (m_build)
			{
				Coord3D at;
				Real turned = 0.0f;
				if (tac.kind == RA3AI::TK_EXACT_EXPANSION)
				{
					// (8D0590, 8C84E0) the state's own heuristic says where, and by which mine
					const std::vector<RA3AI::StateDef::Target> &targets = p.strategicStates[op.state]->targets;
					if (targets.empty() || !m_build->placeToUnpack(u, un.building, *targets.front().def, at, turned))
						continue;
					for (const Object *n : m_nodes)
						if (distance2(*n->getPosition(), at) < distance2(*node->getPosition(), at))
							node = n;
					op.target = node->getID();
					if (TargetSlot *slot = slotOfTactic(op))
						slot->object = op.target;
				}
				else
				{
					// (8C8790) it goes to the mine, and unpacks once it is within Distance of it and not much higher or lower
					const Coord3D &to = *node->getPosition();
					if (distance2(*u->getPosition(), to) >= tac.distance * tac.distance || fabsf(u->getPosition()->z - to.z) >= 35.0f)
					{
						if (u->getAI()->isIdle())
							RA3Orders::aiMoveToPosition(u->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &to, CMD_FROM_AI);
						continue;
					}
					m_build->whereToUnpack(u, un.power, un.building, at, turned);
				}
				RA3Orders::aiPlayerPowerAtLocation(u, spm, &at, turned, 0);
				m_build->noteExpander(u);
				continue;
			}
			// by the mine (told from where it is: its ability takes it there; a miner off work meanwhile): an outpost within Distance of it (the mine in its build radius); a refinery (ExactExpansion,
			// a nanocore) as one is put by a mine
			const Real reach = tac.kind == RA3AI::TK_EXACT_EXPANSION || un.building->isKindOf(KINDOF_CASH_GENERATOR)
			                   ? std::max(p.view.real("RefineryPlacementStartDistanceDelta"), 0.0f) +
			                     p.view.integer("RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp", 3) *
			                     p.view.real("RefineryPlacementIncreaseTickAmount", 60.0f)
			                   : tac.distance;
			Coord3D pos;
			if (!findExpansionPlace(un.building, u, node, reach, pos))
			{
				if (reportFrames() && now % 300 < 30)
					say("%s: %s: no place for %s by the ore mine at %.0f %.0f",
					    TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), p.strategicStates[op.state]->name,
					    un.building->getName().str(), node->getPosition()->x, node->getPosition()->y);
				continue;
			}
			// CustomSageEngine (rules 4, E132 12-01, R43A-18; CSE_RA3_AI_UNPACK_SPOT_OLD) where and turned how as the original's 8893F0
			Real unpackAngle = INVALID_ANGLE;
			unpackSpot(u, un.power, un.building, pos, unpackAngle);
			RA3Orders::aiPlayerPowerAtLocation(u, spm, &pos, unpackAngle, 0);
			if (reportFrames())
				say("%s: %s: %s to unpack at %.0f %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
				    p.strategicStates[op.state]->name, u->getTemplate()->getName().str(), pos.x, pos.y);
		}
}
