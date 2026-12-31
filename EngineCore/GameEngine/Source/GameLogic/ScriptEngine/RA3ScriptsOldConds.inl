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

// RA3ScriptsOldConds.inl -- part of RA3Scripts.cpp: what only the older switches still reach (CSE_RA3_SCRIPT_OPS_OLD=1 first of all): conditions as they were before they
// were checked against 1.12.

Bool isCompletedPlayerObject(const Object *obj)
{
	if (!obj || obj->isEffectivelyDead())
		return FALSE;
	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return FALSE;
	if (const Drawable *d = obj->getDrawable())
		if (d->getModelConditionFlags().test(MODELCONDITION_STRUCTURE_UNPACKING))
			return FALSE;
	return TRUE;
}

void updateUnitAreaExitState(const Object *obj, const AsciiString &areaName, PolygonTrigger *trig)
{
	if (!obj || obj->isEffectivelyDead() || !trig)
		return;
	MapScriptState &st = state();
	const std::pair<ObjectID, std::string> key(obj->getID(), toLowerStr(areaName.str()));
	const Bool inside = isPointInsideTrigger(effectiveObjectPosition(obj), trig);
	if (inside)
	{
		st.unitWasInsideArea.insert(key);
		st.unitExitedArea.erase(key);
	}
	else if (st.unitWasInsideArea.count(key) != 0)
	{
		st.unitExitedArea.insert(key);
	}
}

Bool isObjectDiscoveredByPlayer(const Object *obj, const Player *observer)
{
	if (!obj || obj->isEffectivelyDead() || !observer)
		return FALSE;
	if (obj->getControllingPlayer() == observer)
		return TRUE;
	if (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED))
		return FALSE;
	const Int pIdx = observer->getPlayerIndex();
	if (ThePartitionManager)
	{
		const Coord3D pos = effectiveObjectPosition(obj);
		if (ThePartitionManager->getShroudStatusForPlayer(pIdx, &pos) == CELLSHROUD_CLEAR)
			return TRUE;
	}
	const ObjectShroudStatus st = obj->getShroudedStatus(pIdx);
	return (st == OBJECTSHROUD_CLEAR || st == OBJECTSHROUD_PARTIAL_CLEAR) ? TRUE : FALSE;
}

Bool doesUnitSightTarget(const Object *spotter, const Object *target)
{
	if (!spotter || spotter->isEffectivelyDead() || !target || target->isEffectivelyDead() || spotter == target)
		return FALSE;
	if (target->testStatus(OBJECT_STATUS_STEALTHED) && !target->testStatus(OBJECT_STATUS_DETECTED))
		return FALSE;
	const Real vis = std::max(150.0f, spotter->getVisionRange());
	const Coord3D sp = effectiveObjectPosition(spotter);
	const Coord3D tp = effectiveObjectPosition(target);
	const Real dx = tp.x - sp.x;
	const Real dy = tp.y - sp.y;
	return (dx * dx + dy * dy <= vis * vis) ? TRUE : FALSE;
}

Bool isSpecialPowerReadyForPlayer(Player *p, const AsciiString &powerName)
{
	if (!p || powerName.isEmpty() || !TheGameLogic)
		return FALSE;
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(powerName.str());
	if (!sp)
		return FALSE;
	if (specialPowerAvailabilityForPlayer(p, sp->getName().str()) != POWER_AVAIL_AVAILABLE)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (Object *book = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()))
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(book, sp))
			return (spm->isReady() || now >= spm->getReadyFrame()) ? TRUE : FALSE;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != p)
			continue;
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, sp))
			if (spm->isReady() || now >= spm->getReadyFrame())
				return TRUE;
	}
	return FALSE;
}

Waypoint *findFinalWaypointOfPath(const AsciiString &pathLabel, const Coord3D *nearPos)
{
	if (!TheTerrainLogic || pathLabel.isEmpty())
		return nullptr;
	Coord3D ref = nearPos ? *nearPos : Coord3D{0.0f, 0.0f, 0.0f};
	Waypoint *first = TheTerrainLogic->getClosestWaypointOnPath(&ref, pathLabel);
	if (!first)
	{
		for (Waypoint *w = TheTerrainLogic->getFirstWaypoint(); w; w = w->getNext())
		{
			if (w->getPathLabel1().compareNoCase(pathLabel.str()) == 0
			    || w->getPathLabel2().compareNoCase(pathLabel.str()) == 0
			    || w->getPathLabel3().compareNoCase(pathLabel.str()) == 0)
			{
				first = w;
				break;
			}
		}
	}
	if (!first)
		return nullptr;
	Waypoint *cur = first;
	std::set<const Waypoint *> visited;
	while (cur && visited.insert(cur).second && cur->getNumLinks() > 0)
	{
		Waypoint *nxt = cur->getLink(0);
		if (!nxt || visited.count(nxt) != 0)
			break;
		cur = nxt;
	}
	return cur;
}

/// a condition by the older switches; one nobody knows is not true
Bool evaluateOldCondition(const RA3ScriptCondition *c)
{
	MapScriptState &st = state();
	const AsciiString &sym = c->getRA3Name();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	auto collectTeamOrAITeam = [&](const AsciiString &tName, std::vector<Object *> &members, Team **outTeam = nullptr) -> Bool
	{
		members.clear();
		Team *t = resolveTeam(tName);
		if (outTeam)
			*outTeam = t;
		if (t)
		{
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				if (Object *m = it.cur())
					if (!m->isEffectivelyDead())
						members.push_back(m);
			return TRUE;
		}
		if (RA3AI::campaignSkirmishAINew())
			return RA3AIPlayer::collectAITeamMembers(tName.str(), members);
		return FALSE;
	};

	if (sym == "HAS_FINISHED_VIDEO")
	{
		const AsciiString &vid = paramStr(c, 0);
		return RA3Tutorial::hasFinishedVideo(vid.str()) ? TRUE : FALSE;
	}

	if (sym == "CAMERA_ENTERED_AREA")
	{
		if (!TheTacticalView)
			return FALSE;
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 0));
		return trig ? isPointInsideTrigger(TheTacticalView->getPosition(), trig) : FALSE;
	}

	if (sym == "CAMERA_SCROLL_DISTANCE")
	{
		const Real threshold = paramReal(c, 0, 0.0f);
		if (RA3Tutorial::isInputDisabled() || (TheTacticalView && TheTacticalView->isDoingScriptedCamera()))
			return FALSE;
		auto it = st.condCamBaseline.find(c);
		if (it == st.condCamBaseline.end())
			it = st.condCamBaseline.emplace(c, st.cumScrollDist).first;
		return (st.cumScrollDist - it->second) >= threshold;
	}

	if (sym == "CAMERA_ROTATE_DISTANCE")
	{
		const Real threshold = paramReal(c, 0, 0.0f);
		if (RA3Tutorial::isInputDisabled() || (TheTacticalView && TheTacticalView->isDoingScriptedCamera()))
			return FALSE;
		auto it = st.condCamBaseline.find(c);
		if (it == st.condCamBaseline.end())
			it = st.condCamBaseline.emplace(c, st.cumRotateDeg).first;
		return (st.cumRotateDeg - it->second) >= threshold;
	}

	if (sym == "CAMERA_ZOOM_DISTANCE")
	{
		const Real threshold = paramReal(c, 0, 0.0f);
		if (RA3Tutorial::isInputDisabled() || (TheTacticalView && TheTacticalView->isDoingScriptedCamera()))
			return FALSE;
		auto it = st.condCamBaseline.find(c);
		if (it == st.condCamBaseline.end())
			it = st.condCamBaseline.emplace(c, st.cumZoomDist).first;
		return (st.cumZoomDist - it->second) >= threshold;
	}

	if (sym == "NAMED_DESTROYED")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return (u == nullptr || u->isEffectivelyDead()) ? TRUE : FALSE;
	}

	if (sym == "NAMED_SELECTED")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return isUnitSelectedByLocalPlayer(u);
	}

	if (sym == "NAMED_INSIDE_AREA")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
		if (!u || u->isEffectivelyDead() || !trig)
			return FALSE;
		return isPointInsideTrigger(effectiveObjectPosition(u), trig);
	}

	if (sym == "NAMED_OUTSIDE_AREA")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
		if (!u || u->isEffectivelyDead() || !trig)
			return FALSE;
		return !isPointInsideTrigger(effectiveObjectPosition(u), trig);
	}

	if (sym == "NAMED_EXITED_AREA")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const AsciiString &areaName = paramStr(c, 1);
		PolygonTrigger *trig = resolveTriggerArea(areaName);
		if (!u || u->isEffectivelyDead() || !trig)
			return FALSE;
		updateUnitAreaExitState(u, areaName, trig);
		return st.unitExitedArea.count(std::make_pair(u->getID(), toLowerStr(areaName.str()))) != 0 ? TRUE : FALSE;
	}

	if (sym == "NAMED_REACHED_WAYPOINTS_END")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const AsciiString &pathName = paramStr(c, 1);
		if (!u || u->isEffectivelyDead() || pathName.isEmpty())
			return FALSE;
		const std::pair<ObjectID, std::string> key(u->getID(), toLowerStr(pathName.str()));
		if (st.completedPaths.count(key) != 0)
			return TRUE;
		if (Waypoint *endWp = findFinalWaypointOfPath(pathName, u->getPosition()))
		{
			const Coord3D pos = effectiveObjectPosition(u);
			const Real dx = pos.x - endWp->getLocation()->x;
			const Real dy = pos.y - endWp->getLocation()->y;
			if (dx * dx + dy * dy <= 40.0f * 40.0f)
			{
				st.completedPaths.insert(key);
				return TRUE;
			}
		}
		return FALSE;
	}

	if (sym == "UNIT_HEALTH")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhsPct = paramInt(c, 2, 100);
		if (!u || u->isEffectivelyDead() || !u->getBodyModule())
			return compareInts(0, cmp, rhsPct);
		const Real maxHp = u->getBodyModule()->getMaxHealth();
		const Real curHp = u->getBodyModule()->getHealth();
		const Int pct = (maxHp > 0.0f) ? static_cast<Int>(std::floor((curHp / maxHp) * 100.0f + 0.5f)) : 0;
		return compareInts(pct, cmp, rhsPct);
	}

	if (sym == "UNIT_USING_STANCE")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const Int wantStance = paramInt(c, 1, 0);
		if (!u || u->isEffectivelyDead())
			return FALSE;
		Int curStance = RA3AIUpdateInterface::RA3_STANCE_GUARD;
		if (const RA3StancesBehavior *sb = RA3StancesBehavior::of(u))
			curStance = sb->currentStance();
		else if (const AIUpdateInterface *ai = u->getAI())
			curStance = RA3AIUpdateInterface::fromAI(ai)->getRA3Stance();
		return curStance == wantStance;
	}

	if (sym == "UNIT_HAS_MODELCONDITION")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return unitHasRA3ModelCondition(u, paramStr(c, 1));
	}

	if (sym == "UNIT_HAS_OBJECT_STATUS")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return unitHasRA3ObjectStatus(u, paramStr(c, 1));
	}

	if (sym == "UNIT_HAS_UPGRADE")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const RA3UpgradeTemplate *upg = resolveUpgradeTemplate(paramStr(c, 1).str());
		if (!u || u->isEffectivelyDead() || !upg)
			return FALSE;
		if (RA3ObjectExtension::hasUpgrade(u, upg))
			return TRUE;
		if (upg->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && u->getControllingPlayer() && RA3Player::of(u->getControllingPlayer())->hasRA3UpgradeComplete(upg))
			return TRUE;
		return FALSE;
	}

	if (sym == "BUILDING_GARRISONNED_BY_OBJECT_TYPE")
	{
		Object *bldg = resolveUnit(paramStr(c, 0));
		const AsciiString &objType = paramStr(c, 1);
		Player *player = resolvePlayer(paramStr(c, 2));
		if (!bldg || bldg->isEffectivelyDead() || !bldg->getContain())
			return FALSE;
		const ContainedItemsList *items = bldg->getContain()->getContainedItemsList();
		if (!items)
			return FALSE;
		for (Object *sub : *items)
		{
			if (!sub || sub->isEffectivelyDead())
				continue;
			if (player && sub->getControllingPlayer() != player)
				continue;
			if (objectMatchesTypeOrList(sub, objType))
				return TRUE;
		}
		return FALSE;
	}

	if (sym == "TEAM_DESTROYED")
	{
		Team *t = nullptr;
		std::vector<Object *> members;
		if (!collectTeamOrAITeam(paramStr(c, 0), members, &t))
			return FALSE;
		if (t && st.populatedTeams.count(t) == 0)
			return FALSE;
		return members.empty() ? TRUE : FALSE;
	}

	if (sym == "TEAM_HAS_UNITS")
	{
		std::vector<Object *> members;
		if (!collectTeamOrAITeam(paramStr(c, 0), members))
			return FALSE;
		return !members.empty() ? TRUE : FALSE;
	}

	if (sym == "TEAM_COMPARE_NUM_MEMBERS")
	{
		std::vector<Object *> members;
		collectTeamOrAITeam(paramStr(c, 0), members);
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		return compareInts(static_cast<Int>(members.size()), cmp, rhs);
	}

	if (sym == "PLAYER_TRIGGERED_SPECIAL_POWER")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		if (!p)
			return FALSE;
		const std::string pwr = RA3Tutorial::normalizeName(paramStr(c, 1).str());
		auto it = st.triggeredPowers.find(p->getPlayerIndex());
		return (it != st.triggeredPowers.end() && it->second.count(pwr) != 0) ? TRUE : FALSE;
	}

	if (sym == "PLAYER_TRIGGERED_SPECIAL_POWER_FROM_NAMED")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const std::string pwr = RA3Tutorial::normalizeName(paramStr(c, 1).str());
		Object *u = resolveUnit(paramStr(c, 2));
		if (!p || !u)
			return FALSE;
		auto it = st.triggeredPowersFromUnit.find(std::make_pair(p->getPlayerIndex(), u->getID()));
		return (it != st.triggeredPowersFromUnit.end() && it->second.count(pwr) != 0) ? TRUE : FALSE;
	}

	if (sym == "PLAYER_LOST_OBJECT_TYPE")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const AsciiString &typeOrList = paramStr(c, 1);
		if (!p || typeOrList.isEmpty())
			return FALSE;
		auto it = st.lostObjectTypes.find(p->getPlayerIndex());
		if (it == st.lostObjectTypes.end())
			return FALSE;
		if (isObjectListName(typeOrList))
		{
			auto listIt = st.objectLists.find(toLowerStr(typeOrList.str()));
			if (listIt != st.objectLists.end())
				for (const std::string &entry : listIt->second)
					if (it->second.count(entry) != 0)
						return TRUE;
			return FALSE;
		}
		return it->second.count(RA3Tutorial::normalizeName(typeOrList.str())) != 0 ? TRUE : FALSE;
	}

	if (sym == "PLAYER_HAS_OBJECT_COMPARISON")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &typeOrList = paramStr(c, 3);
		Int count = 0;
		if (p && TheGameLogic)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj) && objectMatchesTypeOrList(obj, typeOrList))
					++count;
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &typeOrList = paramStr(c, 3);
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 4));
		Int count = 0;
		if (p && trig && TheGameLogic)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj) && objectMatchesTypeOrList(obj, typeOrList)
				    && isPointInsideTrigger(effectiveObjectPosition(obj), trig))
					++count;
			}
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_NUMBER_OBJECTS_WITH_MODELCONDITION")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &condStr = paramStr(c, 3);
		Int count = 0;
		if (p && TheGameLogic)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && unitHasRA3ModelCondition(obj, condStr))
					++count;
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_COMPARISON_UNIT_KIND")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &kindStr = paramStr(c, 3);
		Int count = 0;
		if (p)
		{
			if (kindStr.compareNoCase("BEACON") == 0)
			{
				auto bIt = st.activeAIBeacons.find(p->getPlayerIndex());
				if (bIt != st.activeAIBeacons.end() && bIt->second > 0)
					count += bIt->second;
				if (TheGameLogic && TheSageAssetManager)
				{
					for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
						if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && obj->getTemplate()
						    && TheSageAssetManager->gameObjectKindOf(obj->getTemplate()->getName().str(), "BEACON"))
							++count;
				}
			}
			else if (TheGameLogic)
			{
				const int kBit = KindOfMaskType::getSingleBitFromName(kindStr.str());
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (obj->getControllingPlayer() != p || !isCompletedPlayerObject(obj))
						continue;
					if (kBit >= 0 && obj->isKindOf(static_cast<KindOfType>(kBit)))
						++count;
					else if (kBit < 0 && TheSageAssetManager && obj->getTemplate()
					         && TheSageAssetManager->gameObjectKindOf(obj->getTemplate()->getName().str(), kindStr.str()))
						++count;
				}
			}
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "SKIRMISH_PLAYER_HAS_UNITS_IN_AREA")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
		if (!p || !trig || !TheGameLogic)
			return FALSE;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != p || obj->isEffectivelyDead())
				continue;
			if (obj->isKindOf(KINDOF_INERT) || obj->isKindOf(KINDOF_SHRUBBERY) || obj->getID() == RA3Player::of(p)->getRA3SpellBook())
				continue;
			if (isPointInsideTrigger(effectiveObjectPosition(obj), trig))
				return TRUE;
		}
		return FALSE;
	}

	if (sym == "CONDITION_TRUE")
		return TRUE;

	if (sym == "CONDITION_FALSE")
		return FALSE;

	if (sym == "FLAG")
	{
		const std::string key = variableKey(paramStr(c, 0));
		const bool want = (paramInt(c, 1, 1) != 0);
		auto it = st.flags.find(key);
		const bool cur = (it != st.flags.end()) ? it->second : false;
		return cur == want;
	}

	if (sym == "TIMER_EXPIRED")
	{
		// 0x58B810 case 4
		const auto it = st.counters.find(timerKey(paramStr(c, 0)));
		return (it != st.counters.end() && it->second.running && it->second.value < 1) ? TRUE : FALSE;
	}

	if (sym == "COUNTER")
	{
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		return compareInts(counterValue(paramStr(c, 0)), cmp, rhs);
	}

	if (sym == "HAS_FINISHED_AUDIO")
	{
		const std::string key = toLowerStr(paramStr(c, 0).str());
		auto it = st.audioEndFrames.find(key);
		return (it == st.audioEndFrames.end() || now >= it->second) ? TRUE : FALSE;
	}

	if (sym == "NAMED_NOT_DESTROYED")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return (u != nullptr && !u->isEffectivelyDead()) ? TRUE : FALSE;
	}

	if (sym == "MISSION_HOT_SPOT_ACTIVE")
		return RA3Tutorial::isHotSpotActive(paramStr(c, 0).str()) ? TRUE : FALSE;

	if (sym == "UI_STATE_PROPOSITION_STATE")
		return RA3Tutorial::hasProposition(paramStr(c, 0).str()) ? TRUE : FALSE;

	if (sym == "PLAYER_TRIGGERED_SCRIPT_EVENT")
	{
		const AsciiString &ev = paramStr(c, 1);
		if (opsOn() && ev.compareNoCase("ATTACK_MOVE_ISSUED") == 0)	// (0x59AEB0) the event 0
		{
			const Player *p = resolvePlayer(paramStr(c, 0));
			const auto has = p ? st.scriptEvents.find(p->getPlayerIndex()) : st.scriptEvents.end();
			return has != st.scriptEvents.end() && (has->second & 1) != 0;
		}
		// (0x59AEB0) the event 2: made since the last pass, not one that is there
		if (ev.compareNoCase("CONTROL_GROUP_CREATED") == 0 && Sage::isRedAlert3Family() && !(CSE_LOGIC_ENV("CSE_RA3_GROUP_EVENT_OLD") && CSE_LOGIC_ENV("CSE_RA3_GROUP_EVENT_OLD")[0] == '1'))
		{
			const Player *p = resolvePlayer(paramStr(c, 0));
			const auto has = p ? st.scriptEvents.find(p->getPlayerIndex()) : st.scriptEvents.end();
			return has != st.scriptEvents.end() && (has->second & 4) != 0;
		}
		if (RA3Tutorial::hasTriggeredEvent(ev.str()))
			return TRUE;
		if (ev.compareNoCase("CONTROL_GROUP_CREATED") == 0)
		{
			if (Player *p = resolvePlayer(paramStr(c, 0)))
			{
				for (Int sq = 0; sq < NUM_HOTKEY_SQUADS; ++sq)
					if (Squad *s = p->getHotkeySquad(sq))
						if (s->getSizeOfGroup() > 0)
							return TRUE;
			}
		}
		return FALSE;
	}

	// 0x593180: open all the way; what is no gate is not open
	if (sym == "GATE_IS_OPEN")
	{
		const RA3GateOpenAndCloseBehavior *gate = opsOn() ? RA3GateOpenAndCloseBehavior::of(resolveUnit(paramStr(c, 0))) : nullptr;
		return gate && gate->isOpen();
	}

	if (sym == "SKIRMISH_PLAYER_FACTION")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const AsciiString &wantFac = paramStr(c, 1);
		if (!p || wantFac.isEmpty())
			return FALSE;
		const AsciiString side = p->getSide();
		if (side.compareNoCase(wantFac.str()) == 0)
			return TRUE;
		const RA3PlayerTemplate *ra3Pt = RA3Player::techManagerOf(p) ? RA3Player::techManagerOf(p)->getPlayerTemplate() : nullptr;
		if (ra3Pt && ra3Pt->getSide().compareNoCase(wantFac.str()) == 0)
			return TRUE;
		return FALSE;
	}

	if (sym == "PLAYER_HAS_CREDITS")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const Int lhs = (p && p->getMoney()) ? static_cast<Int>(p->getMoney()->countMoney()) : 0;
		return compareInts(lhs, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_PLAYER_TECH")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const RA3PlayerTech *tech = resolvePlayerTech(paramStr(c, 1).str());
		return (p && tech && RA3Player::of(p)->hasRA3Tech(tech)) ? TRUE : FALSE;
	}

	if (campaignScriptsP5On())
	{
		if (sym == "BUILT_BY_PLAYER")
		{
			const AsciiString &typeOrList = paramStr(c, 0);
			Player *p = resolvePlayer(paramStr(c, 1));
			if (!p || typeOrList.isEmpty())
				return FALSE;
			auto it = st.builtTypesByPlayer.find(p->getPlayerIndex());
			if (it == st.builtTypesByPlayer.end())
				return FALSE;
			if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
			{
				auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
				if (lIt != st.objectLists.end())
					for (const std::string &entry : lIt->second)
						if (it->second.count(entry) != 0)
							return TRUE;
				return FALSE;
			}
			return it->second.count(RA3Tutorial::normalizeName(typeOrList.str())) != 0 ? TRUE : FALSE;
		}

		if (sym == "NAMED_OWNED_BY_PLAYER")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			Object *u = resolveUnit(paramStr(c, 1));
			return (p && u && !u->isEffectivelyDead() && u->getControllingPlayer() == p) ? TRUE : FALSE;
		}

		if (sym == "NAMED_BUILDING_IS_EMPTY")
		{
			Object *u = resolveUnit(paramStr(c, 0));
			if (!u || u->isEffectivelyDead())
				return FALSE;
			const ContainModuleInterface *cm = u->getContain();
			return (!cm || cm->getContainCount() == 0) ? TRUE : FALSE;
		}

		if (sym == "NAMED_DYING")
		{
			Object *u = resolveUnit(paramStr(c, 0));
			if (!u)
				return TRUE;
			if (u->isEffectivelyDead() || unitHasRA3ModelCondition(u, AsciiString("DYING")))
				return TRUE;
			return FALSE;	// (a body without health is isEffectivelyDead)
		}

		if (sym == "NAMED_DISCOVERED")
		{
			Player *observer = resolvePlayer(paramStr(c, 0));
			Object *u = resolveUnit(paramStr(c, 1));
			return isObjectDiscoveredByPlayer(u, observer);
		}

		if (sym == "TEAM_DISCOVERED")
		{
			Player *observer = resolvePlayer(paramStr(c, 0));
			Team *t = resolveTeam(paramStr(c, 1));
			if (!observer || !t)
				return FALSE;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				if (isObjectDiscoveredByPlayer(it.cur(), observer))
					return TRUE;
			return FALSE;
		}

		if (sym == "ENEMY_SIGHTED")
		{
			Object *spotter = resolveUnit(paramStr(c, 0));
			const Relationship wantRel = parseScriptRelation(c->getParameter(1));
			Player *targetPlayer = resolvePlayer(paramStr(c, 2));
			if (!spotter || spotter->isEffectivelyDead() || !TheGameLogic)
				return FALSE;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead() || obj == spotter || obj->isKindOf(KINDOF_INERT))
					continue;
				if (targetPlayer && obj->getControllingPlayer() != targetPlayer)
					continue;
				if (spotter->getRelationship(obj) != wantRel)
					continue;
				if (doesUnitSightTarget(spotter, obj))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "ENEMY_SIGHTED_BY_TEAM")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			const Relationship wantRel = parseScriptRelation(c->getParameter(1));
			Player *targetPlayer = resolvePlayer(paramStr(c, 2));
			if (!t || !TheGameLogic)
				return FALSE;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *spotter = it.cur();
				if (!spotter || spotter->isEffectivelyDead())
					continue;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj == spotter || obj->isKindOf(KINDOF_INERT))
						continue;
					if (targetPlayer && obj->getControllingPlayer() != targetPlayer)
						continue;
					if (spotter->getRelationship(obj) != wantRel)
						continue;
					if (doesUnitSightTarget(spotter, obj))
						return TRUE;
				}
			}
			return FALSE;
		}

		if (sym == "TYPE_SIGHTED")
		{
			Object *spotter = resolveUnit(paramStr(c, 0));
			const AsciiString &typeOrList = paramStr(c, 1);
			Player *targetPlayer = resolvePlayer(paramStr(c, 2));
			if (!spotter || spotter->isEffectivelyDead() || typeOrList.isEmpty() || !TheGameLogic)
				return FALSE;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead() || obj == spotter)
					continue;
				if (targetPlayer && obj->getControllingPlayer() != targetPlayer)
					continue;
				if (!objectMatchesTypeOrList(obj, typeOrList))
					continue;
				if (doesUnitSightTarget(spotter, obj))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "TYPE_SELECTED")
		{
			const AsciiString &typeOrList = paramStr(c, 0);
			if (typeOrList.isEmpty() || !TheGameLogic)
				return FALSE;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead())
					continue;
				if (objectMatchesTypeOrList(obj, typeOrList) && isUnitSelectedByLocalPlayer(obj))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "NAMED_ATTACKED_BY_PLAYER")
		{
			Object *u = resolveUnit(paramStr(c, 0));
			Player *atk = resolvePlayer(paramStr(c, 1));
			if (!u || !atk)
				return FALSE;
			auto it = st.unitAttackedByPlayers.find(u->getID());
			return (it != st.unitAttackedByPlayers.end() && it->second.count(atk->getPlayerIndex()) != 0) ? TRUE : FALSE;
		}

		if (sym == "NAMED_ATTACKED_BY_OBJECTTYPE")
		{
			Object *u = resolveUnit(paramStr(c, 0));
			const AsciiString &typeOrList = paramStr(c, 1);
			if (!u || typeOrList.isEmpty())
				return FALSE;
			auto it = st.unitAttackedByTypes.find(u->getID());
			if (it == st.unitAttackedByTypes.end())
				return FALSE;
			if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
			{
				auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
				if (lIt != st.objectLists.end())
					for (const std::string &entry : lIt->second)
						if (it->second.count(entry) != 0)
							return TRUE;
				return FALSE;
			}
			return it->second.count(RA3Tutorial::normalizeName(typeOrList.str())) != 0 ? TRUE : FALSE;
		}

		if (sym == "TEAM_ATTACKED_BY_PLAYER")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			Player *atk = resolvePlayer(paramStr(c, 1));
			if (!t || !atk)
				return FALSE;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				if (Object *m = it.cur())
				{
					auto aIt = st.unitAttackedByPlayers.find(m->getID());
					if (aIt != st.unitAttackedByPlayers.end() && aIt->second.count(atk->getPlayerIndex()) != 0)
						return TRUE;
				}
			}
			return FALSE;
		}

		if (sym == "TEAM_ATTACKED_BY_OBJECTTYPE")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			const AsciiString &typeOrList = paramStr(c, 1);
			if (!t || typeOrList.isEmpty())
				return FALSE;
			const std::string wantNorm = RA3Tutorial::normalizeName(typeOrList.str());
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *m = it.cur();
				if (!m)
					continue;
				auto aIt = st.unitAttackedByTypes.find(m->getID());
				if (aIt == st.unitAttackedByTypes.end())
					continue;
				if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
				{
					auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
					if (lIt != st.objectLists.end())
						for (const std::string &entry : lIt->second)
							if (aIt->second.count(entry) != 0)
								return TRUE;
				}
				else if (aIt->second.count(wantNorm) != 0)
				{
					return TRUE;
				}
			}
			return FALSE;
		}

		if (sym == "SKIRMISH_PLAYER_HAS_BEEN_ATTACKED_BY_PLAYER")
		{
			Player *vic = resolvePlayer(paramStr(c, 0));
			Player *atk = resolvePlayer(paramStr(c, 1));
			if (!vic || !atk)
				return FALSE;
			auto it = st.playerAttackedByPlayers.find(vic->getPlayerIndex());
			return (it != st.playerAttackedByPlayers.end() && it->second.count(atk->getPlayerIndex()) != 0) ? TRUE : FALSE;
		}

		if (sym == "TEAM_IS_ATTACKED_AND_CANNOT_RETALIATE_ANY")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			if (!t)
				return FALSE;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *m = it.cur();
				if (!m || m->isEffectivelyDead())
					continue;
				if (st.attackedUnits.count(m->getID()) != 0 && (!m->isKindOf(KINDOF_CAN_ATTACK) || m->isKindOf(KINDOF_CANNOT_RETALIATE)))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "NAMED_DESTROYED_BY_OBJECTTYPE")
		{
			const std::string unitKey = normalizeScriptKey(paramStr(c, 0));
			const AsciiString &typeOrList = paramStr(c, 1);
			auto it = st.namedDestroyedByTypes.find(unitKey);
			if (it == st.namedDestroyedByTypes.end() || typeOrList.isEmpty())
				return FALSE;
			if (typeOrList.startsWithNoCase("_OBJECT LIST_"))
			{
				auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
				if (lIt != st.objectLists.end())
					for (const std::string &entry : lIt->second)
						if (it->second.count(entry) != 0)
							return TRUE;
				return FALSE;
			}
			return it->second.count(RA3Tutorial::normalizeName(typeOrList.str())) != 0 ? TRUE : FALSE;
		}

		if (sym == "PLAYER_DESTROYED_N_BUILDINGS_PLAYER")
		{
			Player *killer = resolvePlayer(paramStr(c, 0));
			const Int minCount = paramInt(c, 1, 1);
			Player *victim = resolvePlayer(paramStr(c, 2));
			if (!killer || !victim)
				return FALSE;
			auto it = st.destroyedBuildingsByPlayerPair.find(std::make_pair(killer->getPlayerIndex(), victim->getPlayerIndex()));
			const Int count = (it != st.destroyedBuildingsByPlayerPair.end()) ? it->second : 0;
			return count >= minCount ? TRUE : FALSE;
		}

		if (sym == "PLAYER_HAS_NO_POWER")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			return (p && p->getEnergy() && !p->getEnergy()->hasSufficientPower()) ? TRUE : FALSE;
		}

		if (sym == "PLAYER_EXCESS_POWER_COMPARE_VALUE")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::GREATER_EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const Int excess = (p && p->getEnergy()) ? (p->getEnergy()->getProduction() - p->getEnergy()->getConsumption()) : 0;
			return compareInts(excess, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_COMPARISON_POWER_POINTS")
		{
			// IDA 0x58A5C0: compares player tech/protocol points
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::GREATER_EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const Int lhs = (p && RA3Player::techManagerOf(p)) ? RA3Player::techManagerOf(p)->getTechPoints() : 0;
			return compareInts(lhs, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_COMPARISON_UNIT_KIND_IN_TRIGGER_AREA")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const AsciiString &kindStr = paramStr(c, 3);
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 4));
			Int count = 0;
			if (p && trig && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj)
					    && objectMatchesKindOfName(obj, kindStr)
					    && isPointInsideTrigger(effectiveObjectPosition(obj), trig))
						++count;
				}
			}
			return compareInts(count, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA_COMPLETELY_BUILT")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const AsciiString &typeOrList = paramStr(c, 3);
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 4));
			Int count = 0;
			if (p && trig && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj)
					    && !unitHasRA3ObjectStatus(obj, AsciiString("UNPACKING"))
					    && objectMatchesTypeOrList(obj, typeOrList)
					    && isPointInsideTrigger(effectiveObjectPosition(obj), trig))
						++count;
				}
			}
			return compareInts(count, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_NUMBER_OBJECTS_WITH_OBJECT_STATUS")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			const AsciiString &statusStr = paramStr(c, 3);
			Int count = 0;
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
					if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && unitHasRA3ObjectStatus(obj, statusStr))
						++count;
			}
			return compareInts(count, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_NUM_UNITS_WITH_UPGRADE")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int minCount = paramInt(c, 1, 1);
			const RA3UpgradeTemplate *upg = resolveUpgradeTemplate(paramStr(c, 2).str());
			if (!p || !upg || !TheGameLogic)
				return FALSE;
			if (upg->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && RA3Player::of(p)->hasRA3UpgradeComplete(upg))
				return (minCount <= 1) ? TRUE : FALSE;
			Int count = 0;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && RA3ObjectExtension::hasUpgrade(obj, upg))
					++count;
			}
			return count >= minCount ? TRUE : FALSE;
		}

		if (sym == "PLAYER_TRIGGERED_SPECIAL_POWER_IN_AREA")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const std::string pwr = RA3Tutorial::normalizeName(paramStr(c, 1).str());
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 2));
			if (!p || pwr.empty() || !trig)
				return FALSE;
			auto it = st.triggeredPowersAtPos.find(p->getPlayerIndex());
			if (it == st.triggeredPowersAtPos.end())
				return FALSE;
			for (const auto &rec : it->second)
				if (rec.first == pwr && isPointInsideTrigger(rec.second, trig))
					return TRUE;
			return FALSE;
		}

		if (sym == "SKIRMISH_PLAYER_HAS_COMPARISON_GARRISONED")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
			const Int rhs = paramInt(c, 2, 0);
			Int count = 0;
			if (p && TheGameLogic)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || !obj->isKindOf(KINDOF_STRUCTURE))
						continue;
					const ContainModuleInterface *cm = obj->getContain();
					if (!cm || !cm->isGarrisonable() || cm->getContainCount() == 0)
						continue;
					if (cm->getApparentControllingPlayer(p) == p || obj->getControllingPlayer() == p)
						++count;
				}
			}
			return compareInts(count, cmp, rhs);
		}

		if (sym == "SKIRMISH_SPECIAL_POWER_READY")
		{
			return isSpecialPowerReadyForPlayer(resolvePlayer(paramStr(c, 0)), paramStr(c, 1));
		}

		if (sym == "TEAM_ALL_HAS_OBJECT_STATUS")
		{
			std::vector<Object *> members;
			const AsciiString &statusStr = paramStr(c, 1);
			if (!collectTeamOrAITeam(paramStr(c, 0), members) || members.empty())
				return FALSE;
			for (Object *m : members)
				if (!unitHasRA3ObjectStatus(m, statusStr))
					return FALSE;
			return TRUE;
		}

		if (sym == "TEAM_SOME_HAVE_OBJECT_STATUS")
		{
			std::vector<Object *> members;
			const AsciiString &statusStr = paramStr(c, 1);
			if (!collectTeamOrAITeam(paramStr(c, 0), members))
				return FALSE;
			for (Object *m : members)
				if (unitHasRA3ObjectStatus(m, statusStr))
					return TRUE;
			return FALSE;
		}

		if (sym == "TEAM_CREATED")
		{
			if (TeamPrototype *tp = resolveTeamPrototype(paramStr(c, 0)))
			{
				if (st.createdTeamProtos.count(tp) != 0)
					return TRUE;
				if (Team *t = TheTeamFactory ? TheTeamFactory->findTeam(tp->getName()) : nullptr)
				{
					if (st.populatedTeams.count(t) != 0)
						return TRUE;
					for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
						if (Object *m = it.cur())
							if (!m->isEffectivelyDead())
								return TRUE;
				}
			}
			return FALSE;
		}

		if (sym == "TEAM_CAN_PATH_TO_WAYPOINT")
		{
			std::vector<Object *> members;
			Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(paramStr(c, 1)) : nullptr;
			if (!wp || !collectTeamOrAITeam(paramStr(c, 0), members))
				return FALSE;
			for (Object *m : members)
			{
				if (!TheAI || !TheAI->pathfinder())
					return TRUE;
				AIUpdateInterface *ai = m->getAIUpdateInterface();
				if (!ai)
					continue;
				Coord3D dst = *wp->getLocation();
				if (TheAI->pathfinder()->slowDoesPathExist(m, m->getPosition(), &dst))
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "TEAM_HAS_FEWER_THAN_X_UNITS_WITH_KINDOF")
		{
			std::vector<Object *> members;
			collectTeamOrAITeam(paramStr(c, 0), members);
			const Int xLimit = paramInt(c, 1, 0);
			const AsciiString &kindStr = paramStr(c, 2);
			Int count = 0;
			for (Object *m : members)
				if (objectMatchesKindOfName(m, kindStr))
					++count;
			return (count < xLimit) ? TRUE : FALSE;
		}

		if (sym == "TEAM_INSIDE_AREA_PARTIALLY")
		{
			std::vector<Object *> members;
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
			if (!trig || !collectTeamOrAITeam(paramStr(c, 0), members))
				return FALSE;
			for (Object *m : members)
				if (isPointInsideTrigger(effectiveObjectPosition(m), trig))
					return TRUE;
			return FALSE;
		}

		if (sym == "TEAM_INSIDE_AREA_ENTIRELY")
		{
			std::vector<Object *> members;
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
			if (!trig || !collectTeamOrAITeam(paramStr(c, 0), members) || members.empty())
				return FALSE;
			for (Object *m : members)
				if (!isPointInsideTrigger(effectiveObjectPosition(m), trig))
					return FALSE;
			return TRUE;
		}

		if (sym == "TEAM_OUTSIDE_AREA_ENTIRELY")
		{
			std::vector<Object *> members;
			PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
			if (!trig || !collectTeamOrAITeam(paramStr(c, 0), members) || members.empty())
				return FALSE;
			for (Object *m : members)
				if (isPointInsideTrigger(effectiveObjectPosition(m), trig))
					return FALSE;
			return TRUE;
		}

		if (sym == "TEAM_ENTERED_AREA_PARTIALLY")
		{
			Team *t = resolveTeam(paramStr(c, 0));
			const AsciiString &areaName = paramStr(c, 1);
			PolygonTrigger *trig = resolveTriggerArea(areaName);
			if (!t || !trig)
				return FALSE;
			bool anyInside = false;
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			{
				Object *m = it.cur();
				if (m && !m->isEffectivelyDead() && isPointInsideTrigger(effectiveObjectPosition(m), trig))
				{
					anyInside = true;
					break;
				}
			}
			const std::pair<const Team *, std::string> key(t, toLowerStr(areaName.str()));
			if (anyInside)
			{
				if (st.teamWasInsideArea.insert(key).second)
					st.teamEnteredArea.insert(key);
				return st.teamEnteredArea.count(key) != 0 ? TRUE : FALSE;
			}
			st.teamWasInsideArea.erase(key);
			st.teamEnteredArea.erase(key);
			return FALSE;
		}

		if (sym == "COUNTER_COUNTER")
		{
			// IDA 0x589440
			return compareInts(counterValue(paramStr(c, 0)), paramInt(c, 1, RA3ScriptParameter::EQUAL), counterValue(paramStr(c, 2)));
		}

		if (sym == "COUNTER_SECONDS")
		{
			// IDA 0x589530: compares counter frame count against ceil(seconds * 15.0f)
			return compareInts(counterValue(paramStr(c, 0)), paramInt(c, 1, RA3ScriptParameter::EQUAL),
			                   secondsToFrames(paramReal(c, 2, 0.0f)));
		}

		if (sym == "CURRENT_PLATFORM")
		{
			// IDA 0x5739B0: PC build returns TRUE iff platform string is "PC" (FALSE for "360"/"PS3").
			return (paramStr(c, 0).compareNoCase("PC") == 0) ? TRUE : FALSE;
		}

		if (sym == "PLAYER_IS_HUMAN_OR_AI_PERSONALITY")
		{
			// IDA 0x58A450: "Human" checks human controller; otherwise matches that specific player's AI personality
			// (AIPlayer + 2224 AIPersonalityDefinition instance name).
			Player *p = resolvePlayer(paramStr(c, 0));
			const AsciiString &want = paramStr(c, 1);
			if (!p || want.isEmpty())
				return FALSE;
			if (opsOn() && RA3AI::campaignSkirmishAINew() && st.testPlayerPersonalities.count(p->getPlayerIndex()) == 0)
			{
				// (0x58A450) "Human": who has no computer to play for him; else that computer's personality, by its exact name
				const RA3AIPlayer *computer = RA3AIPlayer::of(p);
				if (want.compareNoCase("Human") == 0)
					return computer == nullptr;
				if (!computer)
					return FALSE;
				if (computer->getPersonality())
				{
					const char *name = strrchr(want.str(), ':');
					return _stricmp(computer->getPersonality()->name, name ? name + 1 : want.str()) == 0;
				}
			}
			if (want.compareNoCase("Human") == 0)
				return (p->getPlayerType() == PLAYER_HUMAN) ? TRUE : FALSE;
			if (p->getPlayerType() != PLAYER_COMPUTER)
				return FALSE;
			if (RA3CampaignData5::campaignMissionR3On())
			{
				auto stripPersPrefix = [](const char *s) -> const char *
				{
					if (!s)
						return "";
					const char *lastColon = strrchr(s, ':');
					const char *lastSlash = strrchr(s, '/');
					const char *tail = s;
					if (lastColon && lastColon + 1 > tail)
						tail = lastColon + 1;
					if (lastSlash && lastSlash + 1 > tail)
						tail = lastSlash + 1;
					return tail;
				};
				auto persMatch = [&](const char *have, const char *wanted) -> bool
				{
					if (!have || !*have || !wanted || !*wanted)
						return false;
					if (_stricmp(have, wanted) == 0)
						return true;
					const char *h = stripPersPrefix(have);
					const char *w = stripPersPrefix(wanted);
					if (_stricmp(h, w) == 0)
						return true;
					if (h[0] >= '1' && h[0] <= '9' && _stricmp(h + 1, w) == 0)
						return true;
					if (w[0] >= '1' && w[0] <= '9' && _stricmp(h, w + 1) == 0)
						return true;
					return false;
				};

				auto ovIt = st.testPlayerPersonalities.find(p->getPlayerIndex());
				if (ovIt != st.testPlayerPersonalities.end() && !ovIt->second.empty())
					return persMatch(ovIt->second.c_str(), want.str()) ? TRUE : FALSE;

				// (Phase 2: IDA 0x0058A450) Live RA3AIPlayer personality (+2224 AIPersonalityDefinition)
				if (RA3AI::campaignSkirmishAINew())
				{
					if (const RA3AIPlayer *ra3ai = RA3AIPlayer::of(p))
						if (ra3ai->getPersonality() && persMatch(ra3ai->getPersonality()->name, want.str()))
							return TRUE;
				}

				const AsciiString pName = TheNameKeyGenerator
					? TheNameKeyGenerator->keyToName(p->getPlayerNameKey())
					: AsciiString::TheEmptyString;

				if (TheSidesList && pName.isNotEmpty())
				{
					const NameKeyType aiPersKey = NAMEKEY("aiPersonality");
					for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
					{
						SidesInfo *si = TheSidesList->getSideInfo(i);
						if (!si || !si->getDict())
							continue;
						const AsciiString sidePName = si->getDict()->getAsciiString(TheKey_playerName);
						if (sidePName.compareNoCase(pName.str()) == 0)
						{
							Bool exists = FALSE;
							const AsciiString dictPers = si->getDict()->getAsciiString(aiPersKey, &exists);
							if (exists && dictPers.isNotEmpty() && persMatch(dictPers.str(), want.str()))
								return TRUE;
							break;
						}
					}
				}

				if (RA3CampaignData5::isMissionActive()
				    && !RA3CampaignData5::activeMission().commanderPersonality.empty()
				    && (pName.compareNoCase("Player_2") == 0 || pName.compareNoCase("Player2") == 0))
				{
					if (persMatch(RA3CampaignData5::activeMission().commanderPersonality.c_str(), want.str()))
						return TRUE;
				}

				{
					const Int slot = ThePlayerList->getSlotIndex(p->getPlayerIndex());
					if (slot >= 0 && slot < MAX_SLOTS)
					{
						const char *pers = RA3Game::skirmishAIPersonality(slot);
						if (persMatch(pers, want.str()))
							return TRUE;
					}
				}
				return FALSE;
			}
			for (int slot = 0; slot < 8; ++slot)
			{
				const char *pers = RA3Game::skirmishAIPersonality(slot);
				if (pers && *pers && _stricmp(pers, want.str()) == 0)
					return TRUE;
			}
			return FALSE;
		}

		if (sym == "PLAYER_HAS_KILLED_NAMED_UNIT")
		{
			Player *killer = resolvePlayer(paramStr(c, 0));
			const std::string vicKey = normalizeScriptKey(paramStr(c, 1));
			if (!killer || vicKey.empty())
				return FALSE;
			const char *slash = strchr(paramStr(c, 1).str(), '/');
			const std::string bareKey = (slash && slash[1] != '\0') ? normalizeScriptKey(slash + 1) : vicKey;
			auto it = st.killedNamedUnitsByPlayer.find(killer->getPlayerIndex());
			if (it == st.killedNamedUnitsByPlayer.end())
				return FALSE;
			return (it->second.count(vicKey) != 0 || it->second.count(bareKey) != 0) ? TRUE : FALSE;
		}

		if (sym == "PLAYER_HAS_KILLED_TYPE_UNITS")
		{
			Player *killer = resolvePlayer(paramStr(c, 0));
			const Int minCount = paramInt(c, 1, 1);
			const AsciiString &typeOrList = paramStr(c, 2);
			if (!killer || typeOrList.isEmpty())
				return FALSE;
			Int count = 0;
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
			return count >= minCount ? TRUE : FALSE;
		}

		if (sym == "NAMED_HAS_KILLED_COMPARISON_UNIT_TYPE")
		{
			const AsciiString &rawUnit = paramStr(c, 0);
			const Int cmp = paramInt(c, 1, RA3ScriptParameter::GREATER_EQUAL);
			const Int rhs = paramInt(c, 2, 1);
			const AsciiString &typeOrList = paramStr(c, 3);
			if (opsOn() && !unitOrRemains(rawUnit))		// 0x594DA0
				return FALSE;
			std::string unitKey = normalizeScriptKey(rawUnit);
			if (Object *u = resolveUnit(rawUnit))
				if (u->getName().isNotEmpty())
					unitKey = normalizeScriptKey(u->getName());
			Int count = 0;
			auto it = st.killedTypesByNamedUnit.find(unitKey);
			if (it != st.killedTypesByNamedUnit.end())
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
			return compareInts(count, cmp, rhs);
		}

		if (sym == "PLAYER_HAS_POWER")
		{
			Player *p = resolvePlayer(paramStr(c, 0));
			return (p && p->getEnergy() && p->getEnergy()->hasSufficientPower()) ? TRUE : FALSE;
		}
	}

	if (st.loggedUnknownConditions.insert(sym.str()).second)
	{
		fprintf(stderr, "[ra3scripts] WARNING: unknown RA3 condition '%s'\n", sym.str());
		fflush(stderr);
	}
	return FALSE;
}
