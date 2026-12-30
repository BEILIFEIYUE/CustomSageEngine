// RA3ScriptConds.inl -- Red Alert 3's script conditions as checked, one by one, against ra3_1.12.game (12-23).
//
// Included by RA3Scripts.cpp, once, in front of evaluateRawRA3Condition, which asks checkedCondition first. See
// RA3ScriptOps.inl: a condition is here when the check found ours to differ; the addresses are the original's handlers.
// GGC_RA3_SCRIPT_OPS_OLD=1: none of these, the versions of before the check.

std::vector<Player *> playersOf(const RA3ScriptCondition *c, Int index)
{
	std::vector<Player *> players;
	resolveTargetPlayers(paramStr(c, index), players);
	players.erase(std::remove(players.begin(), players.end(), static_cast<Player *>(nullptr)), players.end());
	return players;
}

/// The objects of a player in one of the game's registered sets (0x4FBA30).
template <class F> void forEachInSet(const std::vector<Player *> &players, Int set, const F &f)
{
	for (const Player *p : players)
	{
		const std::set<ObjectID> ids = RA3GlobalSettings1C::playerObjectSet(p->getPlayerIndex(), set);
		for (const ObjectID id : ids)
			if (const Object *obj = TheGameLogic->findObjectByID(id))
				f(obj);
	}
}

/// 0x58BA30: the object of a name, also a dead one for as long as it is there
Object *unitOrRemains(const AsciiString &raw)
{
	if (exactNames())
		return resolveUnit(raw);
	if (Object *u = resolveUnit(raw))
		return u;
	const MapScriptState &st = state();
	const auto ref = st.unitRefs.find(normalizeScriptKey(raw));
	if (ref != st.unitRefs.end())
		return TheGameLogic->findObjectByID(ref->second);
	const char *slash = strchr(raw.str(), '/');
	const char *name = slash && slash[1] ? slash + 1 : raw.str();
	if (st.namesSeen.count(toLowerStr(name)) != 0)
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->isEffectivelyDead() && obj->getName().compareNoCase(name) == 0)
				return obj;
	return nullptr;
}

/// 0x573F90: the team of a name; asking makes none
Team *teamOf(const AsciiString &raw)
{
	if (exactNames())
		return resolveTeam(raw);
	MapScriptState &st = state();
	Team *const conditionTeam = st.conditionTeam != TEAM_ID_INVALID && TheTeamFactory ? TheTeamFactory->findTeamByID(st.conditionTeam) : nullptr;
	if (raw.compareNoCase("<This Team>") == 0)
		return st.callingTeam ? st.callingTeam : conditionTeam;
	std::string owner, name;
	splitName(raw.str(), owner, name);
	for (Team *t : { st.callingTeam, conditionTeam })
		if (t && name == t->getName().str() && owner == nameOfPlayer(t->getControllingPlayer()))
			return t;
	TeamPrototype *proto = resolveTeamPrototype(raw);
	Team *first = proto ? proto->getFirstItemIn_TeamInstanceList() : nullptr;
	return first && proto->getIsSingleton() && !first->isActive() ? nullptr : first;
}

/// The members a team's condition looks at: the team's, or those of a computer player's team of that name.
struct TeamMembers
{
	Team *team;
	std::vector<Object *> all;		///< the dead ones too
	Bool found;

	explicit TeamMembers(const AsciiString &raw) : team(teamOf(raw)), found(team != nullptr)
	{
		if (team)
			all = RA3Team::membersInOrder(team);
		else if (RA3AI::campaignSkirmishAINew())
			found = RA3AIPlayer::collectAITeamMembers(raw.str(), all) != FALSE;
	}
};

/// 0x83CFC0: what makes a team have units: not dead or on its way out, and not a kind that never counts, a projectile or a helper
Bool isThing(const Object *obj)
{
	if (obj->isEffectivelyDead() || obj->isDestroyed())
		return FALSE;
	const Bool neverCounts = obj->isKindOf(KINDOF_PROJECTILE) || obj->isKindOf(KINDOF_INERT);
	return !neverCounts;
}

/// 0x586330, 0x586F80: the members that can use the surface the script asks about and count in an area
Bool countsInArea(const Object *obj, Int surface, Bool excludeMoveOnly = TRUE)
{
	const AIUpdateInterface *ai = obj->getAI();
	const Bool fits = ai ? (ai->getLocomotorSetValidSurfaces() & (1 << surface)) != 0 : surface == 0;
	return fits && !obj->isEffectivelyDead() && !obj->isKindOf(KINDOF_INERT) && (!excludeMoveOnly || !objectMatchesKindOfName(obj, "MOVE_ONLY"));
}

/// The exact type, or one of an object list's (0x6FE120); not what is equivalent to it.
Bool isTypeOrListed(const ThingTemplate *type, const AsciiString &typeOrList)
{
	const std::string name = RA3Tutorial::normalizeName(type->getName().str());
	const auto list = state().objectLists.find(toLowerStr(typeOrList.str()));
	return list != state().objectLists.end() ? list->second.count(name) != 0 : name == RA3Tutorial::normalizeName(typeOrList.str());
}

Bool isExactlyOfType(const Object *obj, const AsciiString &typeOrList)
{
	return isTypeOrListed(obj->getTemplate(), typeOrList);
}

Bool typeIsKnown(const AsciiString &typeOrList)
{
	const auto list = state().objectLists.find(toLowerStr(typeOrList.str()));
	if (list == state().objectLists.end())
		return resolveThingTemplate(typeOrList.str()) != nullptr;
	for (const std::string &name : list->second)
		if (resolveThingTemplate(name.c_str()))
			return TRUE;
	return FALSE;
}

/// GGC_RA3_SCRIPT_TRACE=2 (a diagnostic): what the players have, when a script finds none of the type
void traceOwned(const std::vector<Player *> &players, const AsciiString &typeOrList)
{
	static const char *s_level = getenv("GGC_RA3_SCRIPT_TRACE");
	if (!s_level || s_level[0] != '2')
		return;
	fprintf(stderr, "[ra3script] f%u none of %s:", TheGameLogic->getFrame(), typeOrList.str());
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (std::find(players.begin(), players.end(), obj->getControllingPlayer()) == players.end())
			continue;
		fprintf(stderr, " %s%s%s%s", obj->getTemplate()->getName().str(), obj->isEffectivelyDead() ? "(dead)" : "",
			obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ? "(building)" : "", RA3WeaponStatuses::isOn(obj, "CLONED") ? "(cloned)" : "");
		const DamageInfo *last = obj->isEffectivelyDead() && obj->getBodyModule() ? obj->getBodyModule()->getLastDamageInfo() : nullptr;
		if (const Object *by = last ? TheGameLogic->findObjectByID(last->in.m_sourceID) : nullptr)
			fprintf(stderr, "[by %s #%u of player %d, type %d, %.0f; relation %d, back %d, command source %d]", by->getTemplate()->getName().str(),
				static_cast<UnsignedInt>(by->getID()), by->getControllingPlayer()->getPlayerIndex(), static_cast<Int>(last->in.m_damageType), last->in.m_amount,
				static_cast<Int>(by->getRelationship(obj)), static_cast<Int>(obj->getRelationship(by)),
				by->getAI() ? static_cast<Int>(by->getAI()->getLastCommandSource()) : -1);
	}
	fputc('\n', stderr);
}

/// 0x587D10: what a player has of a type, finished; also while it unpacks or is being sold
Int countOwned(const std::vector<Player *> &players, const AsciiString &typeOrList)
{
	Int n = 0;
	forEachInSet(players, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
	{
		if (!obj->isEffectivelyDead() && !RA3StructureUnpackUpdate::ra3UnderConstruction(obj) && !RA3WeaponStatuses::isOn(obj, "CLONED")
			&& objectMatchesTypeOrList(obj, typeOrList))
			++n;
	});
	if (n == 0)
		traceOwned(players, typeOrList);
	return n;
}

// ---- units

/// 0x592E40: dead, or gone after there was one
Bool condNamedDestroyed(const RA3ScriptCondition *c)
{
	if (const Object *u = unitOrRemains(paramStr(c, 0)))
		return u->isEffectivelyDead();
	const char *raw = paramStr(c, 0).str();
	if (exactNames())
		return state().namesSeen.count(raw) != 0;
	const char *slash = strchr(raw, '/');
	return state().namesSeen.count(toLowerStr(slash && slash[1] ? slash + 1 : raw)) != 0;
}

/// 0x593B90
Bool condNamedOwnedByPlayer(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 1));
	if (u)
		for (const Player *p : playersOf(c, 0))
			if (u->getControllingPlayer() == p)
				return TRUE;
	return FALSE;
}

/// Its own model conditions, dead or not; those the engine has no bit for are kept by name
Bool hasOwnModelCondition(const Object *u, const AsciiString &condition)
{
	if (!u || condition.isEmpty())
		return FALSE;
	const std::string name = toLowerStr(condition.str());
	const MapScriptState &st = state();
	const auto kept = st.buildingStates.find(u->getID());
	if (kept != st.buildingStates.end())
	{
		const auto until = kept->second.find(name);
		if (until != kept->second.end() && (until->second == 0 || TheGameLogic->getFrame() < until->second))
			return TRUE;
	}
	const auto own = st.customModelConditions.find(u->getID());
	if (own != st.customModelConditions.end() && own->second.count(name) != 0)
		return TRUE;
	const int bit = ModelConditionFlags::getSingleBitFromName(condition.str());
	const Drawable *d = bit >= 0 ? u->getDrawable() : nullptr;
	return d && d->getModelConditionFlags().test(static_cast<ModelConditionFlagType>(bit));
}

/// 0x5940A0
Bool condUnitHasModelCondition(const RA3ScriptCondition *c)
{
	return hasOwnModelCondition(unitOrRemains(paramStr(c, 0)), paramStr(c, 1));
}

/** 0x594350: never. The original compares the killer's template by the type and the name both (0x6FE0E0: ThingTemplate +4 is
	* GameObject's, 0x7ECCF7) with a list whose types are 0 (0x482AE0); 0x593210 and the others set the type to 0 first */
Bool condDestroyedByType(const RA3ScriptCondition *)
{
	return FALSE;
}

/// 0x592F80: where it is itself, also inside something
Bool condNamedInsideArea(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	PolygonTrigger *area = resolveTriggerArea(paramStr(c, 1));
	if (!u || !area)
		return FALSE;
	const Coord3D at = mostUsedOn() ? *u->getPosition() : effectiveObjectPosition(u);
	ICoord3D cell;
	cell.x = static_cast<Int>(at.x);
	cell.y = static_cast<Int>(at.y);
	cell.z = 0;
	return area->pointInTrigger(cell);
}

/// 0x593F70: in the frame it leaves the area, and the next
Bool condNamedExitedArea(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 1));
	return u && area && !u->isKindOf(KINDOF_INERT) && u->didExit(area);
}

/// 0x593430
Bool condUnitHealth(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	const BodyModuleInterface *body = u ? u->getBodyModule() : nullptr;
	if (!body)
		return FALSE;
	const Real whole = body->getInitialHealth();
	const Int percent = whole > 0.0f && !objectMatchesKindOfName(u, "HORDE") ? static_cast<Int>(body->getHealth() * 100.0f / whole) : 0;
	return compareInts(percent, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

/// GGC_RA3_SCRIPT_SEEN_OLD=1: the conditions about seeing and selecting as before 12-25
Bool seenAsOriginal() { return sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_SEEN_OLD")); }

/** 0x593B00, 0x587670: a player has found an object that is not held inside another when it is not hidden from him (0x7185B0: his own are too,
	* a computer sees what fired lately) and at least part of it is out of the shroud (0x6FBA90: 1 or 2) */
Bool isSeenBy(const Object *obj, const Player *p)
{
	if (obj->isDisabledByType(DISABLED_HELD))
		return FALSE;
	const Bool hidden = seenAsOriginal() ? RA3Visibility::hiddenFrom(obj, p)
		: obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED) && obj->getControllingPlayer() != p;
	if (hidden)
		return FALSE;
	switch (obj->getShroudedStatus(p->getPlayerIndex()))
	{
		case OBJECTSHROUD_CLEAR:
		case OBJECTSHROUD_PARTIAL_CLEAR:
			return TRUE;
		default:
			return FALSE;
	}
}

/// 0x593B00
Bool condNamedDiscovered(const RA3ScriptCondition *c)
{
	if (const Object *u = resolveUnit(paramStr(c, 1)))
		for (const Player *p : playersOf(c, 0))
			if (isSeenBy(u, p))
				return TRUE;
	return FALSE;
}

/// 0x587670: a dead one can be found too
Bool condTeamDiscovered(const RA3ScriptCondition *c)
{
	const TeamMembers members(paramStr(c, 1));
	for (const Player *p : playersOf(c, 0))
		for (const Object *m : members.all)
			if ((seenAsOriginal() || !m->isEffectivelyDead()) && isSeenBy(m, p))
				return TRUE;
	return FALSE;
}

/// 0x5935F0
Bool condNamedBuildingIsEmpty(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	const ContainModuleInterface *contain = u ? u->getContain() : nullptr;
	return contain && contain->getContainCount() == 0;
}

/// 0x594B50: the object's own upgrades
Bool condUnitHasUpgrade(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	const RA3UpgradeTemplate *upgrade = resolveUpgradeTemplate(paramStr(c, 1).str());
	return u && upgrade && RA3ObjectExtension::hasUpgrade(u, upgrade);
}

/// 0x594780
Bool condUnitUsingStance(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	const RA3StancesBehavior *stances = u ? RA3StancesBehavior::of(u) : nullptr;
	return stances && stances->currentStance() == paramInt(c, 1, 0);
}

/// 0x593320, 0x593210: who hit it last, if that one is still there
const Object *lastAttackerOf(const Object *u)
{
	const BodyModuleInterface *body = u ? u->getBodyModule() : nullptr;
	const DamageInfo *last = body ? body->getLastDamageInfo() : nullptr;
	return last ? TheGameLogic->findObjectByID(last->in.m_sourceID) : nullptr;
}

/// 0x593320
Bool condNamedAttackedByPlayer(const RA3ScriptCondition *c)
{
	if (const Object *attacker = lastAttackerOf(unitOrRemains(paramStr(c, 0))))
		for (const Player *p : playersOf(c, 1))
			if (attacker->getControllingPlayer() == p)
				return TRUE;
	return FALSE;
}

/// 0x593210
Bool condNamedAttackedByType(const RA3ScriptCondition *c)
{
	const Object *attacker = lastAttackerOf(unitOrRemains(paramStr(c, 0)));
	return attacker && isExactlyOfType(attacker, paramStr(c, 1));
}

/// 0x592ED0
Bool condNamedDying(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	return u && u->isEffectivelyDead();
}

/// 0x593C10: the path it finished last
Bool condNamedReachedWaypointsEnd(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	const AIUpdateInterface *ai = u ? u->getAI() : nullptr;
	const Waypoint *end = ai ? ai->getCompletedWaypoint() : nullptr;
	const AsciiString &path = paramStr(c, 1);
	return end && (end->getPathLabel1() == path || end->getPathLabel2() == path || end->getPathLabel3() == path);
}

/// 0x593630: something of a player's within the unit's own sight (6FCA80), of that relation to it and not hidden
Bool sightsEnemy(const Object *u, Relationship relation, const std::vector<Player *> &players)
{
	const Real range = u->getVisionRange();
	if (range <= 0.0f)
		return FALSE;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if ((condParityOn() && obj == u) || obj->isEffectivelyDead() || obj->getContainedBy() || obj->isKindOf(KINDOF_INERT) || obj->isOffMap() != u->isOffMap()
			|| std::find(players.begin(), players.end(), obj->getControllingPlayer()) == players.end()
			|| u->getRelationship(obj) != relation || objectMatchesKindOfName(obj, "MOVE_ONLY"))
			continue;
		const Bool hidden = condParityOn() ? RA3Visibility::hiddenInScan(obj, u)
			: (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED));
		if (hidden)
			continue;
		const Real reach = condParityOn()
			? (range + u->getGeometryInfo().getBoundingCircleRadius() + obj->getGeometryInfo().getBoundingCircleRadius())
			: range;
		const Real dx = obj->getPosition()->x - u->getPosition()->x, dy = obj->getPosition()->y - u->getPosition()->y;
		if (dx * dx + dy * dy <= reach * reach)
			return TRUE;
	}
	return FALSE;
}

/// 0x593630
Bool condEnemySighted(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	return u && sightsEnemy(u, parseScriptRelation(c->getParameter(1)), playersOf(c, 2));
}

/// 0x5873C0
Bool condEnemySightedByTeam(const RA3ScriptCondition *c)
{
	const std::vector<Player *> players = playersOf(c, 2);
	for (const Object *m : TeamMembers(paramStr(c, 0)).all)
		if (sightsEnemy(m, parseScriptRelation(c->getParameter(1)), players))
			return TRUE;
	return FALSE;
}

/// 0x57E880: an empty team has it too, a missing one not; the dead count
Bool condTeamAllHaveStatus(const RA3ScriptCondition *c)
{
	const TeamMembers team(paramStr(c, 0));
	if (!team.found)
		return FALSE;
	for (const Object *m : team.all)
		if (!(statusModelCondParityOn() ? hasRA3ObjectStatus(m, paramStr(c, 1)) : RA3WeaponStatuses::isOn(m, paramStr(c, 1).str())))
			return FALSE;
	return TRUE;
}

/// 0x594050: a dead one still has its statuses
Bool condUnitHasStatus(const RA3ScriptCondition *c)
{
	return hasRA3ObjectStatus(unitOrRemains(paramStr(c, 0)), paramStr(c, 1));
}

/// 0x57E880, the same
Bool condTeamSomeHaveStatus(const RA3ScriptCondition *c)
{
	const TeamMembers team(paramStr(c, 0));
	return std::any_of(team.all.begin(), team.all.end(), [&](const Object *m) { return hasRA3ObjectStatus(m, paramStr(c, 1)) != FALSE; });
}

/// 0x594CE0
Bool condGarrisonedByType(const RA3ScriptCondition *c)
{
	const Object *building = unitOrRemains(paramStr(c, 0));
	const ContainModuleInterface *contain = building ? building->getContain() : nullptr;
	const ContainedItemsList *inside = contain ? contain->getContainedItemsList() : nullptr;
	if (!inside)
		return FALSE;
	const std::vector<Player *> players = playersOf(c, 2);
	for (const Object *obj : *inside)
		if (obj && isExactlyOfType(obj, paramStr(c, 1)) && std::find(players.begin(), players.end(), obj->getControllingPlayer()) != players.end())
			return TRUE;
	return FALSE;
}

/// 0x588450: the original never finished this one: it is always false
Bool condNever(const RA3ScriptCondition *)
{
	return FALSE;
}

// ---- teams

/// 0x57E2D0
Bool condTeamDestroyed(const RA3ScriptCondition *c)
{
	const TeamMembers members(paramStr(c, 0));
	if (!members.found || (members.team && state().populatedTeams.count(members.team) == 0))
		return FALSE;
	return std::none_of(members.all.begin(), members.all.end(), isThing);
}

/// 0x57E370: any instance of the team (unless <This Team> itself is an instance of that prototype: LABEL_7 tests only that instance)
Bool condTeamHasUnits(const RA3ScriptCondition *c)
{
	const auto counts = [](const Object *m)
	{
		return !m->isEffectivelyDead() && !m->isDestroyed() && !m->isKindOf(KINDOF_STRUCTURE) && !m->isKindOf(KINDOF_PROJECTILE)
			&& !objectMatchesKindOfName(m, "IGNORE_FOR_VICTORY");
	};
	const TeamMembers members(paramStr(c, 0));
	if (std::any_of(members.all.begin(), members.all.end(), counts))
		return TRUE;
	if (condParityOn())
	{
		const MapScriptState &st = state();
		Team *const atHand[] = { st.callingTeam, st.conditionTeam != TEAM_ID_INVALID && TheTeamFactory ? TheTeamFactory->findTeamByID(st.conditionTeam) : nullptr };
		std::string owner, shortName;
		splitName(paramStr(c, 0).str(), owner, shortName);
		for (Team *hand : atHand)
			if (hand != nullptr && isTeamOf(hand->getPrototype(), owner, shortName))
				return FALSE;		// (0x57E370: bound to <This Team> instance; do not fall back to sibling instances)
	}
	TeamPrototype *proto = paramStr(c, 0).compareNoCase("<This Team>") == 0 ? nullptr : resolveTeamPrototype(paramStr(c, 0));
	if (proto)
		for (DLINK_ITERATOR<Team> team = proto->iterate_TeamInstanceList(); !team.done() && team.cur()->hasPlace(); team.advance())
			for (DLINK_ITERATOR<Object> it = team.cur()->iterate_TeamMemberList(); !it.done(); it.advance())
				if (it.cur() && counts(it.cur()))
					return TRUE;
	return FALSE;
}

/// 0x57E650: only from when the team is made until its own scripts have run (Team::updateState)
Bool condTeamCreated(const RA3ScriptCondition *c)
{
	Team *t = teamOf(paramStr(c, 0));
	return t && t->isCreated();
}

/// 0x57F1F0
Bool condTeamCompareNumMembers(const RA3ScriptCondition *c)
{
	const TeamMembers members(paramStr(c, 0));
	if (!members.found)
		return FALSE;
	Int n = 0;
	for (const Object *m : members.all)
	{
		if (m->isEffectivelyDead() || m->isDestroyed() || m->isKindOf(KINDOF_PROJECTILE) || objectMatchesKindOfName(m, "IGNORE_FOR_VICTORY"))
			continue;
		if (m->isKindOf(KINDOF_STRUCTURE) && m->getDrawable()
			&& (m->getDrawable()->getModelConditionFlags().test(MODELCONDITION_AWAITING_CONSTRUCTION)
				|| m->getDrawable()->getModelConditionFlags().test(MODELCONDITION_PARTIALLY_CONSTRUCTED)))
			continue;
		++n;
	}
	return compareInts(n, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

/// 0x57E320
Bool condTeamHasFewerWithKind(const RA3ScriptCondition *c)
{
	const TeamMembers members(paramStr(c, 0));
	if (!members.found)
		return FALSE;
	Int n = 0;
	for (const Object *m : members.all)
		if (!m->isEffectivelyDead() && !RA3StructureUnpackUpdate::ra3UnderConstruction(m) && objectMatchesKindOfName(m, paramStr(c, 2)))
			++n;
	return paramInt(c, 1, 0) > n;
}

/// 0x586330
Bool condTeamInsidePartially(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 1));
	if (area)
		for (const Object *m : TeamMembers(paramStr(c, 0)).all)
			if (countsInArea(m, paramInt(c, 2, 0)) && m->isInside(area))
				return TRUE;
	return FALSE;
}

/// 0x586F80
Bool condTeamInsideEntirely(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 1));
	const TeamMembers members(paramStr(c, 0));
	if (!area || std::none_of(members.all.begin(), members.all.end(), isThing))
		return FALSE;
	Bool any = FALSE;
	for (const Object *m : members.all)
	{
		if (!countsInArea(m, paramInt(c, 2, 0)))
			continue;
		if (!m->isInside(area))
			return FALSE;
		any = TRUE;
	}
	return any;
}

/// 0x587BF0: in the frame one of them enters, and the next
Bool condTeamEnteredPartially(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 1));
	if (!area)
		return FALSE;
	const TeamMembers members(paramStr(c, 0));
	if (condParityOn() && members.team && !members.team->didEnterOrExit())
		return FALSE;		// (0x83D220: team+20 gate)
	for (const Object *m : members.all)
		if (countsInArea(m, paramInt(c, 2, 0), !condParityOn()) && m->didEnter(area))
			return TRUE;
	return FALSE;
}

/// 0x587030: whom the last damage of a member came from; several players are not one of them
Bool condTeamAttackedByPlayer(const RA3ScriptCondition *c)
{
	PlayerMaskType wanted = 0;
	for (const Player *p : playersOf(c, 1))
		BitSet(wanted, p->getPlayerMask());
	for (const Object *m : TeamMembers(paramStr(c, 0)).all)
	{
		const BodyModuleInterface *body = m->getBodyModule();
		const DamageInfo *last = body ? body->getLastDamageInfo() : nullptr;
		if (last && wanted != 0 && last->in.m_sourcePlayerMask == wanted)
			return TRUE;
	}
	return FALSE;
}

/// 0x57E4C0
Bool condTeamAttackedByType(const RA3ScriptCondition *c)
{
	for (const Object *m : TeamMembers(paramStr(c, 0)).all)
	{
		const BodyModuleInterface *body = m->getBodyModule();
		const DamageInfo *last = body ? body->getLastDamageInfo() : nullptr;
		const Object *source = last ? TheGameLogic->findObjectByID(last->in.m_sourceID) : nullptr;
		if (source && isExactlyOfType(source, paramStr(c, 1)))
			return TRUE;
	}
	return FALSE;
}

// ---- players

/// 0x587D10
Bool condPlayerHasObjects(const RA3ScriptCondition *c)
{
	return typeIsKnown(paramStr(c, 3))
		&& compareInts(countOwned(playersOf(c, 0), paramStr(c, 3)), paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

/// 0x5870D0: not what he built but what he has; a list is no type (0x844DF0(ignoreDead=0, ignoreUnderConstruction=1))
Bool condBuiltByPlayer(const RA3ScriptCondition *c)
{
	if (!resolveThingTemplate(paramStr(c, 0).str()))
		return FALSE;
	if (!condParityOn())
		return countOwned(playersOf(c, 1), paramStr(c, 0)) > 0;
	Bool any = FALSE;
	forEachInSet(playersOf(c, 1), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
	{
		if (!any && !RA3StructureUnpackUpdate::ra3UnderConstruction(obj) && !RA3WeaponStatuses::isOn(obj, "CLONED")
			&& objectMatchesTypeOrList(obj, paramStr(c, 0)))
			any = TRUE;
	});
	return any;
}

/// 0x59AC90: fewer of them than when it was asked last, by whatever condition
Bool condPlayerLostType(const RA3ScriptCondition *c)
{
	for (Player *p : playersOf(c, 0))
	{
		const Int now = countOwned(std::vector<Player *>(1, p), paramStr(c, 1));
		Int &last = state().lastTypeCounts[std::make_pair(p->getPlayerIndex(), toLowerStr(paramStr(c, 1).str()))];
		const Bool fewer = now < last;
		last = now;
		if (fewer)
			return TRUE;
	}
	return FALSE;
}

// ---- flags, counters and timers. A counter and a timer are one thing: a number that may be running down

/// what a flag, a counter or a timer of that name is, for one who only asks (0x573B10, 0x57F4A0, 0x58A750): one nobody has set is off, 0, not running
Int numberOf(const AsciiString &name)
{
	const auto known = state().counters.find(variableKey(name));
	return known != state().counters.end() ? known->second.value : 0;
}

/// (0x58AEC0, 0x589440, 0x589530) how two numbers are; a way to compare that is none of the six is never true
template <class Number> Bool compares(Number left, Int how, Number right)
{
	switch (how)
	{
		case 0:  return left < right;
		case 1:  return left <= right;
		case 2:  return left == right;
		case 3:  return left >= right;
		case 4:  return left > right;
		case 5:  return left != right;
		default: return FALSE;
	}
}

/// 0x58B810's case 2, 0x58B1F0
Bool condFlag(const RA3ScriptCondition *c)
{
	if (!countersOn())
		return evaluateOldCondition(c);
	const auto flag = state().flags.find(variableKey(paramStr(c, 0)));
	const Bool on = flag != state().flags.end() && flag->second;
	return on == (paramInt(c, 1, 1) != 0);
}

/// 0x58B810's case 1, 0x58AEC0
Bool condCounter(const RA3ScriptCondition *c)
{
	return countersOn() ? compares<Int>(numberOf(paramStr(c, 0)), paramInt(c, 1, 0), paramInt(c, 2, 0)) : evaluateOldCondition(c);
}

/// 0x589440
Bool condCounterCounter(const RA3ScriptCondition *c)
{
	return countersOn() ? compares<Int>(numberOf(paramStr(c, 0)), paramInt(c, 1, 0), numberOf(paramStr(c, 2))) : evaluateOldCondition(c);
}

/// 0x589530: the seconds as frames, rounded up; less than none is read as a very large number (the original's cast)
Bool condCounterSeconds(const RA3ScriptCondition *c)
{
	if (!countersOn())
		return evaluateOldCondition(c);
	const Real frames = static_cast<Real>(static_cast<UnsignedInt>(secondsToFrames(paramReal(c, 2, 0.0f))));
	return compares<Real>(static_cast<Real>(numberOf(paramStr(c, 0))), paramInt(c, 1, 0), frames);
}

/// 0x58B810's case 4: still running, and nothing left. A timer that was stopped has not expired
Bool condTimerExpired(const RA3ScriptCondition *c)
{
	if (!countersOn())
		return evaluateOldCondition(c);
	const auto timer = state().counters.find(variableKey(paramStr(c, 0)));
	return timer != state().counters.end() && timer->second.running && timer->second.value < 1;
}

// ---- who somebody is, what somebody killed

/// GGC_RA3_SCRIPT_WHO_OLD=1: only a token for one player is somebody in these, and the details that came with it (12-25)
Bool whoOn() { return sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_WHO_OLD")); }

/// GGC_RA3_KILL_RULE_PLAYERS_OLD=1: a kill count is of one player on either side, and a name for several counts nothing
Bool severalKillPlayers() { return whoOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_KILL_RULE_PLAYERS_OLD")); }

/** 0x58A450: one of the players is one no computer plays for ("Human", written just so), or one whose computer has that personality (its AI's
	* +2224, by the name of the asset, 0x880C20). A personality a test has set (RA3Scripts::setTestPersonality) is asked for as before */
Bool condIsPersonality(const RA3ScriptCondition *c)
{
	const std::vector<Player *> players = playersOf(c, 0);
	const AsciiString &wanted = paramStr(c, 1);
	const Bool tested = std::any_of(players.begin(), players.end(), [](const Player *p) { return state().testPlayerPersonalities.count(p->getPlayerIndex()) != 0; });
	if (!whoOn() || !RA3AI::campaignSkirmishAINew() || tested)
		return evaluateOldCondition(c);
	const char *type = strrchr(wanted.str(), ':');
	const char *name = type != nullptr ? type + 1 : wanted.str();
	for (const Player *p : players)
	{
		const RA3AIPlayer *computer = RA3AIPlayer::of(p);
		if (wanted == "Human" ? computer == nullptr
			: computer != nullptr && computer->getPersonality() != nullptr && _stricmp(computer->getPersonality()->name, name) == 0)
			return TRUE;
	}
	return FALSE;
}

/// how many of a type, or of all the types of a list (0x56D700), somebody killed, whoever had them (0x84DEC0, 0x83F8F0)
Int killsOf(const std::map<std::string, Int> &kills, const AsciiString &typeOrList)
{
	const auto of = [&kills](const std::string &type) -> Int
	{
		const auto known = kills.find(type);
		return known != kills.end() ? known->second : 0;
	};
	const auto list = state().objectLists.find(toLowerStr(typeOrList.str()));
	if (list == state().objectLists.end())
		return of(RA3Tutorial::normalizeName(typeOrList.str()));
	Int all = 0;
	for (const std::string &type : list->second)
		all += of(type);
	return all;
}

/// 0x5899E0: at least so many; of the first player the token means
Bool condPlayerKilledType(const RA3ScriptCondition *c)
{
	if (!whoOn())
		return evaluateOldCondition(c);
	const std::vector<Player *> players = playersOf(c, 0);
	if (players.empty())
		return FALSE;
	const auto &all = state().killedTypesByPlayer;
	const auto his = all.find(players.front()->getPlayerIndex());
	return (his != all.end() ? killsOf(his->second, paramStr(c, 2)) : 0) >= paramInt(c, 1, 0);
}

/// 0x594DA0: what all that had the unit's own name killed for its player; nothing for a unit that is not there any more
Bool condNamedKilledType(const RA3ScriptCondition *c)
{
	if (!whoOn())
		return evaluateOldCondition(c);
	const Object *unit = resolveUnit(paramStr(c, 0));
	if (unit == nullptr || unit->getControllingPlayer() == nullptr)
		return FALSE;
	const auto &all = state().killedTypesByNamedUnit;
	// (0x594DA0, 0x84DEC0) its own name, among the kills of the player it has now. GGC_RA3_NAMED_KILLS_OWNER_OLD=1: whoever had it, and by the
	// name it is asked for when it has none
	const Bool ofOwner = sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_NAMED_KILLS_OWNER_OLD"));
	auto its = ofOwner ? all.find(killsOfNameKey(unit->getControllingPlayer(), unit->getName())) : all.find(normalizeScriptKey(unit->getName().isNotEmpty() ? unit->getName() : paramStr(c, 0)));
	return compares<Int>(its != all.end() ? killsOf(its->second, paramStr(c, 3)) : 0, paramInt(c, 1, 0), paramInt(c, 2, 0));
}

/// 0x58A540, 0x847950: the first player the token means killed one of that name once (0x75D230: an enemy's or a neutral's, not an ally's)
Bool condPlayerKilledNamed(const RA3ScriptCondition *c)
{
	if (!whoOn())
		return evaluateOldCondition(c);
	const std::vector<Player *> players = playersOf(c, 0);
	const auto &all = state().killedNamedUnitsByPlayer;
	const auto his = players.empty() ? all.end() : all.find(players.front()->getPlayerIndex());
	if (his == all.end())
		return FALSE;
	if (condParityOn() && exactNames())
		return his->second.count(paramStr(c, 1).str()) != 0;		// (0x847950: exact case match on raw m_name)
	const char *slash = strchr(paramStr(c, 1).str(), '/');
	return his->second.count(normalizeScriptKey(paramStr(c, 1))) != 0
		|| (slash != nullptr && slash[1] != '\0' && his->second.count(normalizeScriptKey(AsciiString(slash + 1))) != 0);
}

/// 0x592EA0
Bool condNamedNotDestroyed(const RA3ScriptCondition *c)
{
	const Object *unit = resolveUnit(paramStr(c, 0));
	return unit != nullptr && !unit->isEffectivelyDead();
}

/** 0x59AC50, 0x599560: a sound no one knows, or none has asked for, has finished; else when it is over for each of the people who play. (Theirs are
	* told by each one's sound device; ours is reckoned from how long it is, so that it is the same everywhere) */
Bool condFinishedAudio(const RA3ScriptCondition *c)
{
	const auto played = state().audioEndFrames.find(toLowerStr(paramStr(c, 0).str()));
	return played == state().audioEndFrames.end() || TheGameLogic->getFrame() >= played->second;
}

/// 0x588E10
Bool condPlayerHasUnitsInArea(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 1));
	Bool any = FALSE;
	if (area)
		forEachInSet(playersOf(c, 0), RA3GlobalSettings1C::SET_UNITS, [&](const Object *obj)
		{
			if (isThing(obj) && !objectMatchesKindOfName(obj, "MOVE_ONLY") && obj->isInside(area))
				any = TRUE;
		});
	return any;
}

/// 0x5864E0: finished or not, unless the script asks for finished ones
Bool typeInArea(const RA3ScriptCondition *c, Bool finished)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 4));
	if (!area)
		return FALSE;
	Int n = 0;
	forEachInSet(playersOf(c, 0), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
	{
		// (0x568E60) a dead one does not count, unless it is a crate
		const Bool counts = !obj->isEffectivelyDead() || (mostUsedOn() && objectMatchesKindOfName(obj, "CRATE"));
		if (counts && !obj->isKindOf(KINDOF_INERT) && isExactlyOfType(obj, paramStr(c, 3)) && obj->isInside(area)
			&& (!finished || obj->getConstructionPercent() == static_cast<Real>(CONSTRUCTION_COMPLETE)))
			++n;
	});
	return compareInts(n, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

/// 0x586B30: everything there of the kind, whoever has it: the set of a player's "everything" asks for no owner (the
/// original's, 0x4D9310)
Bool condKindInArea(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 4));
	if (!area)
		return FALSE;
	Int n = 0;
	forEachInSet(playersOf(c, 0), RA3GlobalSettings1C::SET_PLAYER_EVERYTHING, [&](const Object *obj)
	{
		if (!obj->isEffectivelyDead() && !obj->isKindOf(KINDOF_INERT) && objectMatchesKindOfName(obj, paramStr(c, 3)) && obj->isInside(area))
			++n;
	});
	return compareInts(n, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

/// 0x57EF70: one with nothing to do was hurt in the last 5 seconds by something still there that its weapons are no use against,
/// or that it can neither reach from where it stands nor get to
Bool condTeamCannotRetaliate(const RA3ScriptCondition *c)
{
	const TeamMembers team(paramStr(c, 0));
	for (Object *m : team.all)
	{
		const AIUpdateInterface *ai = m->getAI();
		const BodyModuleInterface *body = m->getBodyModule();
		if (!ai || !ai->isIdle() || !body || !body->getLastDamageInfo() || !body->getLastDamageTimestamp()
			|| *body->getLastDamageTimestamp() + 5 * LOGICFRAMES_PER_SECOND < TheGameLogic->getFrame())
			continue;
		const Object *by = TheGameLogic->findObjectByID(body->getLastDamageInfo()->in.m_sourceID);
		if (!by || by->isEffectivelyDead())
			continue;
		const CanAttackResult can = m->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, by, CMD_FROM_SCRIPT);
		if (can == ATTACKRESULT_POSSIBLE)
			continue;
		RA3Pathfinder *pf = RA3Pathfinder::get();
		if (can != ATTACKRESULT_POSSIBLE_AFTER_MOVING || !pf || !pf->ra3QuickReach("script", m, ai->getPathfindLocoProps(), m->getPosition(), by->getPosition()))
			return TRUE;
	}
	return FALSE;
}

/// What of a player's own the scripts count (set 15; 0x83B700 / 0x589D50 do not filter isEffectivelyDead).
template <class F> Int countSelectable(const RA3ScriptCondition *c, const F &fits)
{
	Int n = 0;
	forEachInSet(playersOf(c, 0), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
	{
		if ((condParityOn() || !obj->isEffectivelyDead()) && fits(obj))
			++n;
	});
	return n;
}

/// 0x5863C0
Bool condNumWithModelCondition(const RA3ScriptCondition *c)
{
	Int n = 0;
	if (scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_COUNT_CONDITION_OLD")))		// (0x83B6C0)
		forEachInSet(playersOf(c, 0), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj) { n += hasOwnModelCondition(obj, paramStr(c, 3)) ? 1 : 0; });
	else
		n = countSelectable(c, [&](const Object *obj) { return unitHasRA3ModelCondition(obj, paramStr(c, 3)); });
	return compareInts(n, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

/// 0x58A320
Bool condNumWithStatus(const RA3ScriptCondition *c)
{
	const Int n = countSelectable(c, [&](const Object *obj) { return hasRA3ObjectStatus(obj, paramStr(c, 3)); });
	return compareInts(n, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

/// 0x589D50: the objects' own upgrades, and of one player only
Bool condNumWithUpgrade(const RA3ScriptCondition *c)
{
	const RA3UpgradeTemplate *upgrade = resolveUpgradeTemplate(paramStr(c, 2).str());
	return upgrade && playersOf(c, 0).size() == 1
		&& countSelectable(c, [&](const Object *obj) { return RA3ObjectExtension::hasUpgrade(obj, upgrade); }) >= paramInt(c, 1, condParityOn() ? 0 : 1);
}

/// 0x5866B0: of the kind, whoever has it (see condKindInArea), finished or not; the beacon of a computer player counts too
Bool condNumOfKind(const RA3ScriptCondition *c)
{
	const std::vector<Player *> players = playersOf(c, 0);
	Int n = 0;
	if (paramStr(c, 3).compareNoCase("BEACON") == 0)
		for (const Player *p : players)
		{
			const auto beacons = state().activeAIBeacons.find(p->getPlayerIndex());
			if (beacons != state().activeAIBeacons.end() && beacons->second > 0)
				++n;
		}
	forEachInSet(players, RA3GlobalSettings1C::SET_PLAYER_EVERYTHING, [&](const Object *obj)
	{
		if (!obj->isEffectivelyDead() && objectMatchesKindOfName(obj, paramStr(c, 3)))
			++n;
	});
	return compareInts(n, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

/// 0x587910: also so for a player there is not
Bool condNoPower(const RA3ScriptCondition *c)
{
	for (const Player *p : playersOf(c, 0))
		if (p->getEnergy() && p->getEnergy()->hasSufficientPower())
			return FALSE;
	return TRUE;
}

/// 0x588040
Bool condExcessPower(const RA3ScriptCondition *c)
{
	for (const Player *p : playersOf(c, 0))
	{
		const Energy *energy = p->getEnergy();
		if (energy && compareInts(energy->getProduction() - energy->getConsumption(), paramInt(c, 1, RA3ScriptParameter::GREATER_EQUAL), paramInt(c, 2, 0)))
			return TRUE;
	}
	return FALSE;
}

/// 0x589180 -> 838E10 (E1): who has hit him, by the player's own record (83BCA0, at each hit on a living one of his): a hit that took nothing counts,
/// and his own. GGC_RA3_PLAYER_ATTACKED_OLD=1: only those that hurt, and not a thing's hit on itself
Bool condPlayerAttacked(const RA3ScriptCondition *c)
{
	const std::vector<Player *> attackers = playersOf(c, 1);
	const Bool hisRecord = RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_PLAYER_ATTACKED_OLD"));
	for (const Player *victim : playersOf(c, 0))
	{
		if (hisRecord)
		{
			for (const Player *attacker : attackers)
				if (victim->getAttackedBy(attacker->getPlayerIndex()))
					return TRUE;
			continue;
		}
		const auto by = state().playerAttackedByPlayers.find(victim->getPlayerIndex());
		if (by == state().playerAttackedByPlayers.end())
			continue;
		for (const Player *attacker : attackers)
			if (by->second.count(attacker->getPlayerIndex()) != 0)
				return TRUE;
	}
	return FALSE;
}

/// 0x588C10: his own that can be garrisoned and are
Bool condNumGarrisoned(const RA3ScriptCondition *c)
{
	for (Player *p : playersOf(c, 0))
	{
		Int n = 0;
		forEachInSet({ p }, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
		{
			const ContainModuleInterface *contain = obj->getContain();
			if (contain && contain->isGarrisonable() && contain->getContainCount() > 0)
				++n;
		});
		if (compareInts(n, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0)))
			return TRUE;
	}
	return FALSE;
}

/// (0x8350D0) what a player has selected and is still there
std::vector<const Object *> selectionOf(Player *p)
{
	std::vector<const Object *> selected;
	if (RA3Player *owner = RA3Player::of(p))
		for (const ObjectID id : owner->getSelectedIDs())
			if (const Object *obj = TheGameLogic->findObjectByID(id))
				selected.push_back(obj);
	return selected;
}

/// 0x56EEF0: of this machine's player, so never in a network game
Bool condTypeSelected(const RA3ScriptCondition *c)
{
	if (!seenAsOriginal())
	{
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (isExactlyOfType(obj, paramStr(c, 0)) && isUnitSelectedByLocalPlayer(obj))
				return TRUE;
		return FALSE;
	}
	if (TheGameLogic->isInMultiplayerGame())
		return FALSE;
	const std::vector<const Object *> selected = selectionOf(ThePlayerList->getLocalPlayer());
	return std::any_of(selected.begin(), selected.end(), [c](const Object *obj) { return isExactlyOfType(obj, paramStr(c, 0)) != FALSE; });
}

/// 0x58A5C0
Bool condPowerPoints(const RA3ScriptCondition *c)
{
	for (const Player *p : playersOf(c, 0))
	{
		const RA3PlayerTechManager *tm = RA3Player::techManagerOf(p);
		if (compareInts(tm ? tm->getTechPoints() : 0, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0)))
			return TRUE;
	}
	return FALSE;
}

// ---- things that happened

/// 0x593E40, 0x587970: every use of a power answers one condition once
Bool takePowerUse(const RA3ScriptCondition *c, const std::function<Bool(const PowerUse &)> &fits)
{
	const std::string name = RA3Tutorial::normalizeName(paramStr(c, 1).str());
	for (const Player *p : playersOf(c, 0))
	{
		std::vector<PowerUse> &uses = state().powerUses[p->getPlayerIndex()];
		for (size_t i = 0; i < uses.size(); ++i)
			if (uses[i].power == name && fits(uses[i]))
			{
				uses.erase(uses.begin() + static_cast<ptrdiff_t>(i));
				return TRUE;
			}
	}
	return FALSE;
}

Bool condTriggeredPower(const RA3ScriptCondition *c)
{
	return takePowerUse(c, [](const PowerUse &) { return TRUE; });
}

/// 0x593E40 with a unit
Bool condTriggeredPowerFromNamed(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 2));
	return u && takePowerUse(c, [u](const PowerUse &use) { return use.source == u->getID(); });
}

/// 0x587970
Bool condTriggeredPowerInArea(const RA3ScriptCondition *c)
{
	PolygonTrigger *area = resolveTriggerArea(paramStr(c, 2));
	return area && takePowerUse(c, [area](const PowerUse &use) { return use.hasTarget && isPointInsideTrigger(use.target, area); });
}

/// 0x588100 with 0x83FA00: a power that is not ready is looked at again when it will be, or in 10 seconds
Bool condPowerReady(const RA3ScriptCondition *c)
{
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(paramStr(c, 1).str());
	if (!sp)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt &next = state().powerLooks[c];
	if (next > now)
		return FALSE;
	UnsignedInt look = now + 10 * LOGICFRAMES_PER_SECOND;
	const auto usable = [sp](const Object *obj) -> Bool
	{
		if (condParityOn() && !sp->ra3UserAllows(obj))
			return FALSE;		// (0x83FA00 checks PreventConditions +56 and RequiredConditions +84)
		return RA3SpecialPowerModule::ra3TargetValid(obj, sp, nullptr, nullptr, nullptr, TRUE);
	};
	for (const Player *p : playersOf(c, 0))
	{
		const Object *book = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook());
		if (const RA3SpecialPowerModule *own = book ? RA3ObjectExtension::specialPowerModule(book, sp) : nullptr)
		{
			if (own->isReady() && usable(book))
				return TRUE;
			look = std::min(look, own->getReadyFrame());
			if (condParityOn())
			{
				// (0x588100: when a matching player's SpellBook has the power but it is not ready/usable, throttle and return FALSE immediately)
				next = look;
				return FALSE;
			}
			continue;
		}
		for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(p->getPlayerIndex(), 15))
		{
			const Object *obj = TheGameLogic->findObjectByID(id);
			if (!obj || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->isDisabled())
				continue;
			const RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule(obj, sp);
			if (power && power->isReady() && usable(obj))
				return TRUE;
		}
	}
	next = look;
	return FALSE;
}

/// 0x57EDC0: whether the team's first member could get there
Bool condTeamCanPath(const RA3ScriptCondition *c)
{
	Team *team = teamOf(paramStr(c, 0));
	const Waypoint *wp = TheTerrainLogic->getWaypointByName(paramStr(c, 1));
	const std::vector<Object *> members = RA3Team::membersInOrder(team);
	const Object *unit = members.empty() ? nullptr : members.front();
	if (!unit || !unit->getAI() || !wp)
		return FALSE;
	RA3Pathfinder *pf = RA3Pathfinder::get();
	return pf && pf->ra3QuickReach("script", unit, unit->getAI()->getPathfindLocoProps(), unit->getPosition(), wp->getLocation());
}

/// 0x573820: a film that has ended answers once
Bool condFinishedVideo(const RA3ScriptCondition *c)
{
	return RA3Tutorial::takeFinishedVideo(paramStr(c, 0).str()) ? TRUE : FALSE;
}

/// 0x598880: from the first time it is asked the area waits for the camera, and the answer stays
Bool condCameraEnteredArea(const RA3ScriptCondition *c)
{
	if (condParityOn())
	{
		// (0x598880) validate trigger area exists first (case-sensitive under exactNames()) before setting m_asked
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 0));
		if (!trig)
			return FALSE;
		Int &area = state().cameraAreas[trig->getTriggerName().str()];
		if (!c->m_asked)
		{
			c->m_asked = TRUE;
			area = CAMERA_AREA_WAITS;
		}
		return area == CAMERA_AREA_ENTERED;
	}
	Int &area = state().cameraAreas[toLowerStr(paramStr(c, 0).str())];
	if (!c->m_asked)
	{
		c->m_asked = TRUE;
		area = CAMERA_AREA_WAITS;
	}
	return area == CAMERA_AREA_ENTERED;
}

/// every frame: which of the waiting areas the camera is in now
void updateCameraAreas()
{
	if (!TheTacticalView || TheGlobalData->m_headless)
		return;
	const Coord3D at = TheTacticalView->getPosition();
	for (auto &kv : state().cameraAreas)
		if (kv.second == CAMERA_AREA_WAITS)
			if (PolygonTrigger *area = resolveTriggerArea(AsciiString(kv.first.c_str())))
				if (isPointInsideTrigger(at, area))
					kv.second = CAMERA_AREA_ENTERED;
}

typedef Bool (*CheckedCondition)(const RA3ScriptCondition *c);

/// 0x593870, 0x9977E0: one of that type of those players within the unit's sight, on the same side of the map's
/// border and not invisible to it. A player there is none of: no
Bool condTypeSighted(const RA3ScriptCondition *c)
{
	const Object *spotter = unitOrRemains(paramStr(c, 0));
	const std::vector<Player *> owners = playersOf(c, 2);
	if (!spotter || owners.empty())
		return FALSE;
	const Coord3D &from = *spotter->getPosition();
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj == spotter || obj->isEffectivelyDead() || obj->isOffMap() != spotter->isOffMap()
			|| (condParityOn() && (obj->getContainedBy() != nullptr || obj->isKindOf(KINDOF_INERT)))
			|| std::find(owners.begin(), owners.end(), obj->getControllingPlayer()) == owners.end())
			continue;
		const Bool hidden = condParityOn() ? RA3Visibility::hiddenInScan(obj, spotter)
			: (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED));
		if (hidden)
			continue;
		const Real reach = spotter->getVisionRange() + spotter->getGeometryInfo().getBoundingCircleRadius() + obj->getGeometryInfo().getBoundingCircleRadius();
		if (sqr(obj->getPosition()->x - from.x) + sqr(obj->getPosition()->y - from.y) <= sqr(reach) && isExactlyOfType(obj, paramStr(c, 1)))
			return TRUE;
	}
	return FALSE;
}

/// 0x593D00: not in a network game. One of the people who still play has something of the object's own name selected (0x83C1A0, 0x838E70)
Bool condNamedSelected(const RA3ScriptCondition *c)
{
	if (TheGameLogic->isInMultiplayerGame())
		return FALSE;
	const Object *u = resolveUnit(paramStr(c, 0));
	if (!seenAsOriginal())
		return isUnitSelectedByLocalPlayer(u);
	for (Int i = 0; u != nullptr && i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p == nullptr || p->getPlayerType() != PLAYER_HUMAN || !p->isPlayableSide() || !p->isPlayerActive())
			continue;
		for (const Object *selected : selectionOf(p))
			if (selected->getName() == u->getName())
				return TRUE;
	}
	return FALSE;
}

/** 0x556C40, 0x556D00, 0x556D70: the way the camera went since the map began (kind 0 scrolled, 1 turned, 2 its height), told
	* once when it is more than what the condition asked last asks for; a condition's first look takes back what was told */
Bool cameraMoved(const RA3ScriptCondition *c, Int kind)
{
	MapScriptState::CameraWay &way = state().cameraWays[kind];
	const Real wanted = paramReal(c, 0, 0.0f);
	const Bool firstLook = condParityOn() ? !c->m_asked : state().condCamBaseline.emplace(c, 0.0f).second;
	if (firstLook)
	{
		if (condParityOn())
			c->m_asked = TRUE;		// (0x556C40 / 0x556D00 / 0x556D70: Condition+68 persisted in xfer)
		way.told = 0.0f;
		way.wanted = wanted;
		way.waiting = TRUE;
	}
	return way.told > wanted;
}

// ---- those only Uprising's maps ask (its table has them under the same numbers)

/// 0x594130, 0x57EBE0
Bool compareDistance(const Coord3D &from, const Coord3D &to, const RA3ScriptCondition *c)
{
	Coord3D d = from;
	d.sub(to);
	const Real distance = d.length(), wanted = paramReal(c, 3, 0.0f);
	switch (paramInt(c, 2, 0))
	{
		case RA3ScriptParameter::LESS_THAN:		return distance < wanted;
		case RA3ScriptParameter::LESS_EQUAL:	return distance <= wanted;
		case RA3ScriptParameter::EQUAL:				return distance == wanted;
		case RA3ScriptParameter::GREATER_EQUAL:	return distance >= wanted;
		case RA3ScriptParameter::GREATER:			return distance > wanted;
		case RA3ScriptParameter::NOT_EQUAL:		return distance != wanted;
	}
	return FALSE;
}

/// 0x594130: as the crow flies, heights too
Bool condDistanceOfUnits(const RA3ScriptCondition *c)
{
	const Object *from = unitOrRemains(paramStr(c, 0)), *to = unitOrRemains(paramStr(c, 1));
	return from && to && compareDistance(*from->getPosition(), *to->getPosition(), c);
}

/// 0x83CA00: the middle of the living ones, whatever they are; FALSE: no unit nor building among them (0x83CFC0)
Bool middleOfLiving(const TeamMembers &team, Coord3D &middle)
{
	if (std::none_of(team.all.begin(), team.all.end(), isThing))
		return FALSE;
	Int n = 0;
	middle.zero();
	for (const Object *m : team.all)
		if (!m->isEffectivelyDead() && !m->isDestroyed())
		{
			middle.add(*m->getPosition());
			++n;
		}
	middle.scale(1.0f / static_cast<Real>(n));
	return TRUE;
}

/// 0x57EBE0
Bool condDistanceOfTeams(const RA3ScriptCondition *c)
{
	Coord3D from, to;
	return middleOfLiving(TeamMembers(paramStr(c, 0)), from) && middleOfLiving(TeamMembers(paramStr(c, 1)), to)
		&& compareDistance(from, to, c);
}

/// (0x594BA0, 0x4D8C80) charged, and 0x83FA00 lets it
Bool canUsePowerNow(const Object *obj, const RA3SpecialPowerTemplate *sp)
{
	const RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule(obj, sp);
	if (!power || !power->isReady())
		return FALSE;
	if (condParityOn() && !sp->ra3UserAllows(obj))
		return FALSE;
	return RA3SpecialPowerModule::ra3TargetValid(obj, sp, nullptr, nullptr, nullptr, TRUE);
}

/** 0x594BA0: a unit that does not have the power at all is not looked at again for 10 seconds; one that has it, but it is not ready or not to be used
	* now (0x83FA00), is asked every time (0x594C98), and so is one that is not finished or disabled. GGC_RA3_SCRIPT_SEEN_OLD=1: a look every time */
Bool condUnitPowerReady(const RA3ScriptCondition *c)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt &next = state().powerLooks[c];
	if (seenAsOriginal() && next > now)
		return FALSE;
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(paramStr(c, 1).str());
	const Object *u = unitOrRemains(paramStr(c, 0));
	if (!sp || !u || u->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || u->isDisabled())
		return FALSE;
	const RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule(u, sp);
	const auto validForUser = [&]()
	{
		return (!condParityOn() || sp->ra3UserAllows(u)) && RA3SpecialPowerModule::ra3TargetValid(u, sp, nullptr, nullptr, nullptr, TRUE);
	};
	UnsignedInt look = now + 10 * LOGICFRAMES_PER_SECOND;
	if (power != nullptr && recheckedOn())
		return power->isReady() && validForUser();
	if (power && validForUser())
	{
		if (power->isReady())
			return TRUE;
		look = std::min(look, power->getReadyFrame());
	}
	next = look;
	return FALSE;
}

/// 0x57E930, 0x4D8C80: whether all (allReady=TRUE) or any (allReady=FALSE) members can use the command's power or take its upgrade now
Bool isTeamCommandButtonReady(const AsciiString &teamName, const AsciiString &commandName, Bool allReady)
{
	RA3UIData::Command command;
	if (!RA3UIData::command(commandName.str(), command))
		return FALSE;
	const RA3SpecialPowerTemplate *sp = command.power.empty() ? nullptr : resolveSpecialPowerTemplate(command.power.c_str());
	const RA3UpgradeTemplate *upgrade = command.upgrade.empty() ? nullptr : resolveUpgradeTemplate(command.upgrade.c_str());
	const TeamMembers members(teamName);
	if (!members.found)
		return FALSE;
	for (const Object *m : members.all)
	{
		if (!m)
			continue;
		if (condParityOn())
		{
			// (0x57E930: members lacking the command's SpecialPowerModule are skipped rather than failing allReady)
			const Bool hasTarget = sp ? (RA3ObjectExtension::specialPowerModule(m, sp) != nullptr) : (upgrade != nullptr);
			if (!hasTarget)
				continue;
		}
		const Bool ready = sp ? canUsePowerNow(m, sp)
			: (upgrade && RA3ObjectExtension::affectedByUpgrade(m, upgrade) && !RA3ObjectExtension::hasUpgrade(m, upgrade));
		if (ready && !allReady)
			return TRUE;
		if (!ready && allReady)
			return FALSE;
	}
	return allReady;
}

Bool condTeamCommandReady(const RA3ScriptCondition *c)
{
	return isTeamCommandButtonReady(paramStr(c, 1), paramStr(c, 2), FALSE);
}

/// 0x587750
Bool condTeamOwnedByPlayer(const RA3ScriptCondition *c)
{
	const Team *team = teamOf(paramStr(c, 1));
	const std::vector<Player *> players = playersOf(c, 0);
	return team && std::find(players.begin(), players.end(), team->getControllingPlayer()) != players.end();
}

/// 0x587CB0, 0x83D2D0
Bool condTeamExitedPartially(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 1));
	if (!area)
		return FALSE;
	const TeamMembers members(paramStr(c, 0));
	if (condParityOn() && members.team && !members.team->didEnterOrExit())
		return FALSE;		// (0x83D2D0: team+20 gate)
	for (const Object *m : members.all)
		if (countsInArea(m, paramInt(c, 2, 0), !condParityOn()) && m->didExit(area))
			return TRUE;
	return FALSE;
}

/** 0x57EE50: it asks for the health in per cent, but counts every member in both numbers it divides, the dead too: 100 as long
	* as there is one, 0 for none. The original's mistake, as it is */
Bool condTeamHealth(const RA3ScriptCondition *c)
{
	const TeamMembers team(paramStr(c, 0));
	if (!team.found)
		return FALSE;
	const Bool any = std::any_of(team.all.begin(), team.all.end(), [](const Object *m) {
		return !m->isKindOf(KINDOF_INERT) && !objectMatchesKindOfName(m, "IGNORED_IN_GUI") && !objectMatchesKindOfName(m, "HORDE"); });
	return compareInts(any ? 100 : 0, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

const std::unordered_map<std::string, CheckedCondition> &checkedConditions()
{
	static const std::unordered_map<std::string, CheckedCondition> s_conditions = {
		{ "NAMED_DESTROYED", condNamedDestroyed },
		{ "NAMED_OWNED_BY_PLAYER", condNamedOwnedByPlayer },
		{ "NAMED_INSIDE_AREA", condNamedInsideArea },
		{ "NAMED_OUTSIDE_AREA", [](const RA3ScriptCondition *c) -> Bool { return !condNamedInsideArea(c); } },		// 0x5931F0
		{ "NAMED_EXITED_AREA", condNamedExitedArea },
		{ "UNIT_HEALTH", condUnitHealth },
		{ "NAMED_DISCOVERED", condNamedDiscovered },
		{ "TEAM_DISCOVERED", condTeamDiscovered },
		{ "NAMED_BUILDING_IS_EMPTY", condNamedBuildingIsEmpty },
		{ "UNIT_HAS_UPGRADE", condUnitHasUpgrade },
		{ "UNIT_USING_STANCE", condUnitUsingStance },
		{ "NAMED_ATTACKED_BY_PLAYER", condNamedAttackedByPlayer },
		{ "NAMED_ATTACKED_BY_OBJECTTYPE", condNamedAttackedByType },
		{ "NAMED_DYING", condNamedDying },
		{ "NAMED_REACHED_WAYPOINTS_END", condNamedReachedWaypointsEnd },
		{ "ENEMY_SIGHTED", condEnemySighted },
		{ "ENEMY_SIGHTED_BY_TEAM", condEnemySightedByTeam },
		{ "PLAYER_DESTROYED_N_BUILDINGS_PLAYER", condNever },
		{ "TEAM_ALL_HAS_OBJECT_STATUS", condTeamAllHaveStatus },
		{ "UNIT_HAS_OBJECT_STATUS", condUnitHasStatus },
		{ "UNIT_HAS_MODELCONDITION", condUnitHasModelCondition },
		{ "NAMED_DESTROYED_BY_OBJECTTYPE", condDestroyedByType },
		{ "TEAM_SOME_HAVE_OBJECT_STATUS", condTeamSomeHaveStatus },
		{ "BUILDING_GARRISONNED_BY_OBJECT_TYPE", condGarrisonedByType },
		{ "PLAYER_HAS_NUMBER_OBJECTS_WITH_MODELCONDITION", condNumWithModelCondition },
		{ "PLAYER_HAS_NUMBER_OBJECTS_WITH_OBJECT_STATUS", condNumWithStatus },
		{ "PLAYER_HAS_NUM_UNITS_WITH_UPGRADE", condNumWithUpgrade },
		{ "PLAYER_HAS_COMPARISON_UNIT_KIND", condNumOfKind },
		{ "PLAYER_HAS_NO_POWER", condNoPower },
		{ "PLAYER_EXCESS_POWER_COMPARE_VALUE", condExcessPower },
		{ "SKIRMISH_PLAYER_HAS_BEEN_ATTACKED_BY_PLAYER", condPlayerAttacked },
		{ "TYPE_SELECTED", condTypeSelected },
		{ "SKIRMISH_PLAYER_HAS_COMPARISON_GARRISONED", condNumGarrisoned },
		{ "TEAM_IS_ATTACKED_AND_CANNOT_RETALIATE_ANY", condTeamCannotRetaliate },
		{ "TEAM_DESTROYED", condTeamDestroyed },
		{ "TEAM_HAS_UNITS", condTeamHasUnits },
		{ "TEAM_CREATED", condTeamCreated },
		{ "TEAM_COMPARE_NUM_MEMBERS", condTeamCompareNumMembers },
		{ "TEAM_HAS_FEWER_THAN_X_UNITS_WITH_KINDOF", condTeamHasFewerWithKind },
		{ "TEAM_INSIDE_AREA_PARTIALLY", condTeamInsidePartially },
		{ "TEAM_INSIDE_AREA_ENTIRELY", condTeamInsideEntirely },
		// 0x586FE0
		{ "TEAM_OUTSIDE_AREA_ENTIRELY", [](const RA3ScriptCondition *c) -> Bool { return !condTeamInsideEntirely(c) && !condTeamInsidePartially(c); } },
		{ "TEAM_ENTERED_AREA_PARTIALLY", condTeamEnteredPartially },
		{ "TEAM_ATTACKED_BY_PLAYER", condTeamAttackedByPlayer },
		{ "TEAM_ATTACKED_BY_OBJECTTYPE", condTeamAttackedByType },
		{ "PLAYER_HAS_OBJECT_COMPARISON", condPlayerHasObjects },
		{ "BUILT_BY_PLAYER", condBuiltByPlayer },
		{ "PLAYER_LOST_OBJECT_TYPE", condPlayerLostType },
		{ "SKIRMISH_PLAYER_HAS_UNITS_IN_AREA", condPlayerHasUnitsInArea },
		{ "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA", [](const RA3ScriptCondition *c) -> Bool { return typeInArea(c, FALSE); } },
		{ "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA_COMPLETELY_BUILT", [](const RA3ScriptCondition *c) -> Bool { return typeInArea(c, TRUE); } },
		{ "PLAYER_HAS_COMPARISON_UNIT_KIND_IN_TRIGGER_AREA", condKindInArea },
		{ "PLAYER_HAS_COMPARISON_POWER_POINTS", condPowerPoints },
		{ "PLAYER_TRIGGERED_SPECIAL_POWER", condTriggeredPower },
		{ "PLAYER_TRIGGERED_SPECIAL_POWER_FROM_NAMED", condTriggeredPowerFromNamed },
		{ "PLAYER_TRIGGERED_SPECIAL_POWER_IN_AREA", condTriggeredPowerInArea },
		{ "SKIRMISH_SPECIAL_POWER_READY", condPowerReady },
		{ "TEAM_CAN_PATH_TO_WAYPOINT", condTeamCanPath },
		{ "NAMED_NOT_DESTROYED", condNamedNotDestroyed },
		{ "PLAYER_IS_HUMAN_OR_AI_PERSONALITY", condIsPersonality },
		{ "PLAYER_HAS_KILLED_TYPE_UNITS", condPlayerKilledType },
		{ "PLAYER_HAS_KILLED_NAMED_UNIT", condPlayerKilledNamed },
		{ "NAMED_HAS_KILLED_COMPARISON_UNIT_TYPE", condNamedKilledType },
		{ "MISSION_HOT_SPOT_ACTIVE", [](const RA3ScriptCondition *c) -> Bool { return RA3Tutorial::isHotSpotActive(paramStr(c, 0).str()); } },	// 0x556F10
		{ "CURRENT_PLATFORM", [](const RA3ScriptCondition *c) -> Bool { return paramStr(c, 0) == "PC"; } },		// 0x5739B0
		{ "HAS_FINISHED_AUDIO", condFinishedAudio },
		{ "CONDITION_FALSE", [](const RA3ScriptCondition *) -> Bool { return FALSE; } },		// 0x58B810's case 0
		{ "CONDITION_TRUE", [](const RA3ScriptCondition *) -> Bool { return TRUE; } },		// its case 3
		{ "FLAG", condFlag },
		{ "COUNTER", condCounter },
		{ "COUNTER_COUNTER", condCounterCounter },
		{ "COUNTER_SECONDS", condCounterSeconds },
		{ "TIMER_EXPIRED", condTimerExpired },
		{ "TYPE_SIGHTED", condTypeSighted },
		{ "NAMED_SELECTED", condNamedSelected },
		{ "CAMERA_SCROLL_DISTANCE", [](const RA3ScriptCondition *c) { return cameraMoved(c, 0); } },
		{ "CAMERA_ROTATE_DISTANCE", [](const RA3ScriptCondition *c) { return cameraMoved(c, 1); } },
		{ "CAMERA_ZOOM_DISTANCE", [](const RA3ScriptCondition *c) { return cameraMoved(c, 2); } },
		{ "HAS_FINISHED_VIDEO", condFinishedVideo },
		{ "DISTANCE_BETWEEN_OBJ", condDistanceOfUnits },
		{ "DISTANCE_BETWEEN_TEAM", condDistanceOfTeams },
		{ "UNIT_SPECIAL_POWER_READY", condUnitPowerReady },
		{ "SKIRMISH_COMMAND_BUTTON_READY_PARTIAL", condTeamCommandReady },
		{ "TEAM_OWNED_BY_PLAYER", condTeamOwnedByPlayer },
		{ "TEAM_EXITED_AREA_PARTIALLY", condTeamExitedPartially },
		{ "EVAL_TEAM_HEALTH", condTeamHealth },
		{ "CAMERA_ENTERED_AREA", condCameraEnteredArea },
	};
	return s_conditions;
}

// ---- SAGE 2.0 conditions used by C&C3 single-player campaign missions (ra3_1.12.game IDA E1/E2)

/// 0x593F10 -> 0x6FC020: non-INERT resolved unit entered the trigger area on this frame or the previous frame
Bool condNamedEnteredArea(const RA3ScriptCondition *c)
{
	const Object *u = resolveUnit(paramStr(c, 0));
	const PolygonTrigger *area = (u && !u->isKindOf(KINDOF_INERT)) ? resolveTriggerArea(paramStr(c, 1)) : nullptr;
	return area != nullptr && u->didEnter(area);
}

/// 0x589260 (E1): iterates param 0's SET_UNITS_AND_STRUCTURES (excluding KINDOF_INERT) and tests whether any is
/// OBJECTSHROUD_CLEAR (1) or OBJECTSHROUD_PARTIAL_CLEAR (2) for any player in param 1 (1:1 original parameter order).
Bool condPlayerDiscoveredPlayer(const RA3ScriptCondition *c)
{
	const std::vector<Player *> observers = playersOf(c, 1);
	if (observers.empty())
		return FALSE;
	const std::vector<Player *> owners = playersOf(c, 0);
	if (owners.empty())
		return FALSE;
	Bool discovered = FALSE;
	for (const Player *obs : observers)
	{
		const Int obsIdx = obs->getPlayerIndex();
		forEachInSet(owners, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
		{
			if (discovered || obj->isKindOf(KINDOF_INERT))
				return;
			const ObjectShroudStatus st = obj->getShroudedStatus(obsIdx);
			if (st == OBJECTSHROUD_CLEAR || st == OBJECTSHROUD_PARTIAL_CLEAR)
				discovered = TRUE;
		});
		if (discovered)
			return TRUE;
	}
	return FALSE;
}

/// 0x589210 (E1): trigger area exists and !ScriptCond72 (SKIRMISH_PLAYER_HAS_UNITS_IN_AREA)
Bool condPlayerIsOutsideArea(const RA3ScriptCondition *c)
{
	return resolveTriggerArea(paramStr(c, 1)) != nullptr && !condPlayerHasUnitsInArea(c);
}

/// 0x587C50 -> 0x83D380 (E1): team+20 gate, at least one surface-matching member exited the area, and none remain inside
Bool condTeamExitedEntirely(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 1));
	if (!area)
		return FALSE;
	const TeamMembers members(paramStr(c, 0));
	if (!members.found || (members.team && !members.team->didEnterOrExit()))
		return FALSE;
	Bool anyCounted = FALSE;
	Bool anyExited = FALSE;
	Bool anyInside = FALSE;
	const Int surface = paramInt(c, 2, 0);
	for (const Object *m : members.all)
	{
		if (!m || !countsInArea(m, surface, FALSE))
			continue;
		anyCounted = TRUE;
		if (m->didExit(area))
			anyExited = TRUE;
		else if (m->isInside(area))
			anyInside = TRUE;
	}
	return anyCounted && anyExited && !anyInside;
}

/// 0x57EF70 with a3=0 (E1): TEAM_IS_ATTACKED_AND_CANNOT_RETALIATE_ALL (every non-null member was hurt in last 5s while idle and cannot retaliate)
Bool condTeamCannotRetaliateAll(const RA3ScriptCondition *c)
{
	const TeamMembers team(paramStr(c, 0));
	if (!team.found)
		return FALSE;
	Bool testedAny = FALSE;
	for (Object *m : team.all)
	{
		if (!m)
			continue;
		const AIUpdateInterface *ai = m->getAI();
		const BodyModuleInterface *body = m->getBodyModule();
		if (!ai || !ai->isIdle() || !body || !body->getLastDamageInfo() || !body->getLastDamageTimestamp()
			|| *body->getLastDamageTimestamp() + 5 * LOGICFRAMES_PER_SECOND < TheGameLogic->getFrame())
			return FALSE;
		const Object *by = TheGameLogic->findObjectByID(body->getLastDamageInfo()->in.m_sourceID);
		if (!by || by->isEffectivelyDead())
			return FALSE;
		testedAny = TRUE;
		const CanAttackResult can = m->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, by, CMD_FROM_SCRIPT);
		if (can == ATTACKRESULT_POSSIBLE)
			return FALSE;
		RA3Pathfinder *pf = RA3Pathfinder::get();
		if (can == ATTACKRESULT_POSSIBLE_AFTER_MOVING && pf
			&& pf->ra3QuickReach("script", m, ai->getPathfindLocoProps(), m->getPosition(), by->getPosition()))
			return FALSE;
	}
	return testedAny;
}

/// 0x556EA0 -> 0x4D7640 (E1): tests campaign flag bit in active campaign manager
Bool condTestCampaignFlag(const RA3ScriptCondition *c)
{
	return RA3CampaignData5::testCampaignFlag(paramInt(c, 0, -1), paramStr(c, 0).str()) ? TRUE : FALSE;
}

/// 0x594800 -> 0x6FDAE0 (E1): checks contain count > 0 on primary object (unwrapping HORDE if present)
Bool condUnitHasPassenger(const RA3ScriptCondition *c)
{
	const Object *u = resolveUnit(paramStr(c, 0));
	if (!u)
		return FALSE;
	if (const RA3HordeContain *horde = RA3HordeContain::of(u))
	{
		if (const Object *primary = horde->getSpeaker())
			u = primary;
		else if (!horde->getMemberIDs().empty())
			if (const Object *first = TheGameLogic->findObjectByID(horde->getMemberIDs().front()))
				u = first;
	}
	const ContainModuleInterface *cm = u ? u->getContain() : nullptr;
	return cm != nullptr && cm->getContainCount() > 0;
}

/// 0x594A20 + 0xCAFB70..0xCAFB88 (E1+E2): param 0 = panel flag string (case-sensitive strcmp), param 1 = named unit
Bool condUnitTestObjectPanelFlags(const RA3ScriptCondition *c)
{
	const Object *u = resolveUnit(paramStr(c, 1));
	if (!u)
		return FALSE;
	const char *flag = paramStr(c, 0).str();
	if (strcmp(flag, "Enabled") == 0)
		return !u->testScriptStatusBit(OBJECT_STATUS_SCRIPT_DISABLED);
	if (strcmp(flag, "Powered") == 0)
		return !u->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNPOWERED);
	if (strcmp(flag, "Indestructible") == 0)
		return u->getBodyModule() != nullptr && u->getBodyModule()->isIndestructible();
	if (strcmp(flag, "Unsellable") == 0)
		return u->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSELLABLE);
	if (strcmp(flag, "Selectable") == 0)
		return u->isSelectable();
	if (strcmp(flag, "AI Recruitable") == 0)
		return u->getAI() != nullptr && u->getAI()->isRecruitable();
	if (strcmp(flag, "Player Targetable") == 0)
		return u->testScriptStatusBit(OBJECT_STATUS_SCRIPT_TARGETABLE);
	return FALSE;
}

const std::unordered_map<std::string, CheckedCondition> &cc3CheckedConditions()
{
	static const std::unordered_map<std::string, CheckedCondition> s_cc3Conditions = {
		{ "NAMED_ENTERED_AREA", condNamedEnteredArea },
		{ "SKIRMISH_PLAYER_HAS_DISCOVERED_PLAYER", condPlayerDiscoveredPlayer },
		{ "SKIRMISH_PLAYER_IS_OUTSIDE_AREA", condPlayerIsOutsideArea },
		{ "TEAM_EXITED_AREA_ENTIRELY", condTeamExitedEntirely },
		{ "TEAM_IS_ATTACKED_AND_CANNOT_RETALIATE_ALL", condTeamCannotRetaliateAll },
		{ "TEST_CAMPAIGN_FLAG", condTestCampaignFlag },
		{ "UNIT_HAS_PASSENGER", condUnitHasPassenger },
		{ "UNIT_TEST_OBJECT_PANEL_FLAGS", condUnitTestObjectPanelFlags },
	};
	return s_cc3Conditions;
}

// ---- SAGE 2.0 conditions verified in KW 1.02 IDA (kw_1.02.game.i64 E1/E2; gated strictly to Game::KanesWrath)

/// KW 1.02 0x005443D0 -> 0x004A5D36 -> 0x004A3A7A (E1): PLAYER_ALL_DESTROYED (id=5, parm 0 = SIDE)
Bool condKwPlayerAllDestroyed(const RA3ScriptCondition *c)
{
	const UnsignedInt minFrame = TheGlobalData ? 0u : 25u;
	if (TheGameLogic->getFrame() < minFrame)
		return FALSE;
	for (const Player *p : playersOf(c, 0))
		if (p && p->hasAnyObjects())
			return FALSE;
	return TRUE;
}

/// KW 1.02 0x00551FCF -> 0x004A0328 (E1): TEAM_ENTERED_AREA_ENTIRELY (id=40, parms: TEAM, TRIGGER_AREA, INT surface)
Bool condKwTeamEnteredEntirely(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 1));
	if (!area)
		return FALSE;
	const TeamMembers members(paramStr(c, 0));
	if (!members.found || (members.team && !members.team->didEnterOrExit()))
		return FALSE;
	Bool anyEntered = FALSE;
	Bool anyOutside = FALSE;
	const Int surface = paramInt(c, 2, 0);
	for (const Object *m : members.all)
	{
		if (!m || !countsInArea(m, surface, FALSE))
			continue;
		if (m->didEnter(area))
			anyEntered = TRUE;
		else if (!m->isInside(area))
			anyOutside = TRUE;
	}
	return anyEntered && !anyOutside;
}

/// KW 1.02 0x0055A77D -> 0x005F53D8 (E1): UNIT_HAS_GAINED_LEVEL (id=115, parm 0 = UNIT)
Bool condKwUnitHasGainedLevel(const RA3ScriptCondition *c)
{
	const Object *u = resolveUnit(paramStr(c, 0));
	const RA3ExperienceTracker *tracker = u ? RA3ObjectExtension::experienceTracker(u) : nullptr;
	if (!u || !tracker)
		return FALSE;
	Int startRank = 1;
	if (TheRA3ExperienceLevelStore)
	{
		const RA3ExperienceLevelTemplate *lowest = TheRA3ExperienceLevelStore->findNextLevel(
			u->getTemplate(), 0, RA3ExperienceLevelStore::isCurrentGameSinglePlayer());
		if (lowest)
			startRank = lowest->getRank();
	}
	return tracker->getCurrentRank() > startRank;
}

/// KW 1.02 0x00544579 (E1): PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA_WITH_UPGRADE (id=108, 6 parms)
Bool condKwTypeInAreaWithUpgrade(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 4));
	if (!area)
		return FALSE;
	const AsciiString &upgStr = paramStr(c, 5);
	const RA3UpgradeTemplate *upgrade = upgStr.isNotEmpty() ? resolveUpgradeTemplate(upgStr.str()) : nullptr;
	Int n = 0;
	forEachInSet(playersOf(c, 0), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
	{
		if (upgrade)
		{
			const RA3Player *owner = RA3Player::of(obj->getControllingPlayer());
			const Bool hasUpg = RA3ObjectExtension::hasUpgrade(obj, upgrade)
				|| (owner && owner->hasRA3UpgradeComplete(upgrade));
			if (!hasUpg)
				return;
		}
		const Bool counts = !obj->isEffectivelyDead() || objectMatchesKindOfName(obj, "CRATE");
		if (counts && !obj->isKindOf(KINDOF_INERT) && isExactlyOfType(obj, paramStr(c, 3)) && obj->isInside(area))
			++n;
	});
	return compareInts(n, paramInt(c, 1, RA3ScriptParameter::EQUAL), paramInt(c, 2, 0));
}

/// KW 1.02 0x0055938D (E1): PLAYER_HAS_NUMBER_UNITS_DISTANCE_FROM_OBJECT (id=159, 5 parms: SIDE, COMPARISON, INT, REAL dist, UNIT)
Bool condKwNumUnitsDistanceFromObject(const RA3ScriptCondition *c)
{
	const Int targetCount = paramInt(c, 2, 0);
	const Real rawDist = std::max(0.0f, paramReal(c, 3, 0.0f));
	const Object *refObj = resolveUnit(paramStr(c, 4));
	Int n = 0;
	if (refObj)
	{
		const Coord3D refPos = *refObj->getPosition();
		const Real maxDistSq = rawDist * rawDist;
		forEachInSet(playersOf(c, 0), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
		{
			if (n > targetCount || obj->isEffectivelyDead() || obj->isDestroyed() || obj->isKindOf(KINDOF_INERT))
				return;
			const Coord3D *p = obj->getPosition();
			const Real dx = p->x - refPos.x;
			const Real dy = p->y - refPos.y;
			const Real dz = p->z - refPos.z;
			if (dx * dx + dy * dy + dz * dz <= maxDistSq)
				++n;
		});
	}
	return compareInts(n, paramInt(c, 1, RA3ScriptParameter::EQUAL), targetCount);
}

const std::unordered_map<std::string, CheckedCondition> &kwCheckedConditions()
{
	static const std::unordered_map<std::string, CheckedCondition> s_kwConditions = {
		{ "PLAYER_ALL_DESTROYED", condKwPlayerAllDestroyed },
		{ "TEAM_ENTERED_AREA_ENTIRELY", condKwTeamEnteredEntirely },
		{ "UNIT_HAS_GAINED_LEVEL", condKwUnitHasGainedLevel },
		{ "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA_WITH_UPGRADE", condKwTypeInAreaWithUpgrade },
		{ "PLAYER_HAS_NUMBER_UNITS_DISTANCE_FROM_OBJECT", condKwNumUnitsDistanceFromObject },
	};
	return s_kwConditions;
}

/// Whether the condition is one of these; its answer then.
Bool checkedCondition(const RA3ScriptCondition *c, Bool &answer)
{
	if (!opsOn() || !TheGameLogic)
		return FALSE;
	const auto it = checkedConditions().find(c->getRA3Name().str());
	if (it != checkedConditions().end())
	{
		answer = it->second(c);
		return TRUE;
	}
	if (Sage::tiberiumCampaignMissionsOn())
	{
		const auto cc3It = cc3CheckedConditions().find(c->getRA3Name().str());
		if (cc3It != cc3CheckedConditions().end())
		{
			answer = cc3It->second(c);
			return TRUE;
		}
	}
	if (Sage::kwCampaignMissionsOn())
	{
		if (Sage::kwMetaGameAIScriptOn() && KWMetaGame::TheKWMetaGameLogic().evaluateScriptCondition(c->getRA3Name().str(), c, answer))
			return TRUE;
		const auto kwIt = kwCheckedConditions().find(c->getRA3Name().str());
		if (kwIt != kwCheckedConditions().end())
		{
			answer = kwIt->second(c);
			return TRUE;
		}
	}
	return FALSE;
}
