// RA3ScriptOps.inl -- Red Alert 3's script actions as checked, one by one, against ra3_1.12.game (12-23).
//
// Included by RA3Scripts.cpp, once, in front of executeSingleRA3Action, which asks runCheckedAction first. An action is
// here when the check found ours to differ; the addresses are the original's handlers. The same name in Zero Hour's
// ScriptActions.cpp means nothing here. GGC_RA3_SCRIPT_OPS_OLD=1: none of these, the versions of before the check.

std::vector<Player *> playersOf(const RA3ScriptAction *a, Int index)
{
	std::vector<Player *> players;
	resolveTargetPlayers(actStr(a, index), players);
	players.erase(std::remove(players.begin(), players.end(), static_cast<Player *>(nullptr)), players.end());
	return players;
}

/// 0x585650, 0x841FB0: the player's own list and nothing else
void opAllowDisallowOneBuilding(const RA3ScriptAction *a)
{
	const std::string name = RA3Tutorial::normalizeName(actStr(a, 1).str());
	if (name.empty())
		return;
	for (const Player *p : playersOf(a, 0))
	{
		std::set<std::string> &list = state().disallowedBuildings[p->getPlayerIndex()];
		if (actBool(a, 2))
			list.erase(name);
		else
			list.insert(name);
	}
}

/// 0x559B70: the type's buildability for everyone: 0 yes, 1 without prerequisites, 2 no, 3 computer players only
void opTechtreeModifyBuildability(const RA3ScriptAction *a)
{
	const Int code = actInt(a, 1, 0);
	const ThingTemplate *tmpl = resolveThingTemplate(actStr(a, 0).str());
	if (tmpl && TheGameLogic && code >= BSTATUS_YES && code < BSTATUS_NUM_TYPES)
		TheGameLogic->setBuildableStatusOverride(tmpl, static_cast<BuildableStatus>(code));
}

/// 0x5835F0 and its kin: every player the name stands for
void opSetCanBuildBase(const RA3ScriptAction *a, Bool on)
{
	for (Player *p : playersOf(a, 0))
		p->setCanBuildBase(on);
}

void opSetCanBuildUnits(const RA3ScriptAction *a, Bool on)
{
	for (Player *p : playersOf(a, 0))
		p->setCanBuildUnits(on);
}

/// 0x583640: the player's buildings of the type stop working (or work again); what he may build stays
void opSetFactoriesEnabled(const RA3ScriptAction *a, Bool on)
{
	if (const ThingTemplate *tmpl = resolveThingTemplate(actStr(a, 1).str()))
		for (Player *p : playersOf(a, 0))
			p->setObjectsEnabled(tmpl->getName(), on);
}

/// 0x584890: only the cap; Money asks it for every income (0x8493A0, incomeUnderCap)
void opSetMoneyCap(const RA3ScriptAction *a)
{
	for (const Player *p : playersOf(a, 0))
		state().playerMoneyCap[p->getPlayerIndex()] = actInt(a, 1, 0);
}

/// 0x584800, 0x5848E0: a script's money is above the cap, and no share of it goes to an ally
class ScriptMoney
{
public:
	ScriptMoney() { ++s_scriptMoney; }
	~ScriptMoney() { --s_scriptMoney; }
	ScriptMoney(const ScriptMoney &) = delete;
	ScriptMoney &operator=(const ScriptMoney &) = delete;
	static Int s_scriptMoney;

private:
	const RA3Player::NoCheatScope m_noCheat;
};
Int ScriptMoney::s_scriptMoney = 0;

void opSetMoney(const RA3ScriptAction *a)
{
	const ScriptMoney scope;
	for (Player *p : playersOf(a, 0))
	{
		p->getMoney()->withdraw(p->getMoney()->countMoney(), FALSE);
		if (actInt(a, 1, 0) > 0)
			p->getMoney()->deposit(static_cast<UnsignedInt>(actInt(a, 1, 0)), FALSE, FALSE);
	}
}

void opGiveMoney(const RA3ScriptAction *a)
{
	const ScriptMoney scope;
	const Int amount = actInt(a, 1, 0);
	for (Player *p : playersOf(a, 0))
	{
		if (amount < 0)
			p->getMoney()->withdraw(static_cast<UnsignedInt>(-amount));
		else
			p->getMoney()->deposit(static_cast<UnsignedInt>(amount));
	}
}

/// 0x585DA0: how many points the ranks may give in all (0x854850); what the player has stays
void opSetMaxPowerPoints(const RA3ScriptAction *a)
{
	for (Player *p : playersOf(a, 0))
		if (RA3PlayerTechManager *tm = RA3Player::techManagerOf(p))
			tm->setMaxTechPoints(actInt(a, 1, 0));
}

/// 0x585E10, 0x8394D0
void opSetPowerPoints(const RA3ScriptAction *a)
{
	const Int points = actInt(a, 1, 0);
	for (Player *p : playersOf(a, 0))
		if (RA3PlayerTechManager *tm = RA3Player::techManagerOf(p))
		{
			const Int most = tm->getMaxTechPoints();
			tm->setTechPoints(most <= 0 || points + tm->getTechPoints() <= most ? points : most);
		}
}

/// 0x585CB0: the protocol the power needs, if it needs one
void opGrantSpecialPower(const RA3ScriptAction *a)
{
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 0).str());
	if (!sp || !sp->getRequiredPlayerTech())
		return;
	for (Player *p : playersOf(a, 1))
		if (RA3PlayerTechManager *tm = RA3Player::techManagerOf(p))
			tm->grantTech(sp->getRequiredPlayerTech());
}

/// 0x584960: the spell book, or else the player's oldest object that has the power
RA3SpecialPowerModule *scriptPowerOf(const Player *p, const RA3SpecialPowerTemplate *sp)
{
	if (!p || !sp || !TheGameLogic)
		return nullptr;
	if (const Object *book = TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()))
		if (RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule(book, sp))
			return power;
	RA3SpecialPowerModule *oldest = nullptr;
	ObjectID oldestID = INVALID_ID;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != p || (oldest && obj->getID() > oldestID))
			continue;
		if (RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule(obj, sp))
		{
			oldest = power;
			oldestID = obj->getID();
		}
	}
	return oldest;
}

/// 0x584C30, 0x7B5F30: fired by a script, ready or not
void opPlayerFirePowerAtWaypoint(const RA3ScriptAction *a)
{
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
	if (!sp || !wp)
		return;
	for (const Player *p : playersOf(a, 0))
		if (RA3SpecialPowerModule *power = scriptPowerOf(p, sp))
			power->doSpecialPowerAtLocation(wp->getLocation(), INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
}

/// 0x58FD70
void opNamedFirePowerAtWaypoint(const RA3ScriptAction *a)
{
	const Object *u = resolveUnit(actStr(a, 0));
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
	if (!u || !sp || !wp)
		return;
	if (RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule(u, sp))
		power->doSpecialPowerAtLocation(wp->getLocation(), INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
}

/// 0x590EB0, 0x56EB00: the conditions USER_1 .. USER_10 by their number, 1 for any other
void opSetUserModelCondition(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	if (!u)
		return;
	Int number = actInt(a, 1, 1);
	if (number < 1 || number > 10)
		number = 1;
	AsciiString name;
	name.format("USER_%d", number);
	applyModelConditionToObject(u, name, 0.0f, actBool(a, 2));
}

/// 0x592AE0: the words are the original's own list of disabled types; one it does not know is DEFAULT
void setDisabledByWord(Object *u, const AsciiString &word, Bool on)
{
	if (word.compareNoCase("TEMPORARILY_BUSY") == 0)
	{
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI(u->getAIUpdateInterface()))
		{
			if (on)
				ai->ra3StartFreeze(UPDATE_SLEEP_FOREVER);
			else
				ai->ra3ClearFreeze();
		}
		return;
	}
	static const struct { const char *word; DisabledType type; } s_types[] = {
		{ "USER_PARALYZED", DISABLED_PARALYZED },
		{ "EMP", DISABLED_EMP },
		{ "HELD", DISABLED_HELD },
		{ "PARALYZED", DISABLED_PARALYZED },
		{ "UNMANNED", DISABLED_UNMANNED },
		{ "UNDERPOWERED", DISABLED_UNDERPOWERED },
		{ "FREEFALL", DISABLED_FREEFALL },
		{ "SCRIPT_DISABLED", DISABLED_SCRIPT_DISABLED },
		{ "SCRIPT_UNDERPOWERED", DISABLED_SCRIPT_UNDERPOWERED },
	};
	DisabledType type = DISABLED_DEFAULT;
	for (const auto &t : s_types)
		if (word.compareNoCase(t.word) == 0)
			type = t.type;
	if (on)
		u->setDisabled(type);
	else
		u->clearDisabled(type);
}

void opSetDisabled(const RA3ScriptAction *a)
{
	if (Object *u = resolveUnit(actStr(a, 0)))
		setDisabledByWord(u, actStr(a, 1), actBool(a, 2));
}

/// 0x585FA0, 0x79F420: off the map by the units' own way; one that has none dies
void opUnitsFlee(const RA3ScriptAction *a)
{
	std::vector<ObjectID> units;
	for (const Player *p : playersOf(a, 0))
	{
		const std::set<ObjectID> &all = RA3GlobalSettings1C::playerObjectSet(p->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS);
		units.insert(units.end(), all.begin(), all.end());
	}
	for (const ObjectID id : units)
	{
		Object *obj = TheGameLogic->findObjectByID(id);
		if (!obj || obj->isEffectivelyDead())
			continue;
		if (RA3RunOffMapBehavior *away = RA3RunOffMapBehavior::of(obj))
			away->triggerRunOffMap();
		else
			obj->kill();
	}
}

/// 0x57BB30: the player by his very name: <This Player> and the like stand for no one here (the original's)
void opOverrideRelationToTeam(const RA3ScriptAction *a)
{
	Player *p = ThePlayerList && TheNameKeyGenerator ? ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(actStr(a, 0))) : nullptr;
	const Team *team = resolveTeam(actStr(a, 1));
	if (p && team)
		p->setTeamRelationship(team, parseScriptRelation(a->getParameter(2)));
}

/// 0x592730: the units with stances
void opSetStance(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	if (u && RA3StancesBehavior::of(u))
		setStanceOnObject(u, actInt(a, 1, 0));
}

/// 0x585B60: the present health stays unless the script wants it full
void opSetMaxHealth(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	BodyModuleInterface *body = u ? u->getBodyModule() : nullptr;
	const Real health = actReal(a, 1, 0.0f);
	if (body && health > 0.0f)
		body->setMaxHealth(health, actBool(a, 2) ? FULLY_HEAL : SAME_CURRENTHEALTH);
}

/// 0x58F3B0: the object's own colour, whoever has it
void opCustomColor(const RA3ScriptAction *a)
{
	if (Object *u = resolveUnit(actStr(a, 0)))
		u->setCustomIndicatorColor(static_cast<Color>(actInt(a, 1, 0)));
}

/// 0x5915E0, 0x591580: an order for the unit's AI; without one nothing turns
void opFaceWaypoint(const RA3ScriptAction *a)
{
	const Object *u = resolveUnit(actStr(a, 0));
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	if (AIUpdateInterface *ai = u && wp ? const_cast<Object *>(u)->getAIUpdateInterface() : nullptr)
		ai->aiFacePosition(wp->getLocation(), CMD_FROM_SCRIPT);
}

void opFaceNamed(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	Object *target = resolveUnit(actStr(a, 1));
	if (AIUpdateInterface *ai = u && target ? u->getAIUpdateInterface() : nullptr)
		ai->aiFaceObject(target, CMD_FROM_SCRIPT);
}

/// 0x58ECD0: finds its way from point to point, as an ordinary order; only NAMED_FOLLOW_WAYPOINTS_EXACT goes straight
void opFollowWaypointsStartingAt(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	AIUpdateInterface *ai = u ? u->getAIUpdateInterface() : nullptr;
	if (!ai || !TheTerrainLogic)
		return;
	Waypoint *start = TheTerrainLogic->getWaypointByName(actStr(a, 2));
	if (!start)
		start = TheTerrainLogic->getClosestWaypointOnPath(u->getPosition(), actStr(a, 1));
	if (start)
		ai->aiFollowWaypointPath(start, CMD_FROM_SCRIPT);
}

// ---- orders to teams

/// 0x83C8D0: the members of a team that take the scripts' orders: with an AI, finished, and no one's slave
std::vector<Object *> commandableMembers(Team *team)
{
	std::vector<Object *> members;
	if (!team)
		return members;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		Object *m = it.cur();
		if (!m || !m->getAIUpdateInterface() || m->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			continue;
		SlavedUpdateInterface *slave = nullptr;
		for (BehaviorModule **b = m->getBehaviorModules(); *b && !slave; ++b)
			slave = (*b)->getSlavedUpdateInterface();
		if (!slave || slave->getSlaverID() == INVALID_ID)
			members.push_back(m);
	}
	return members;
}

AIGroupPtr groupOf(const std::vector<Object *> &members)
{
	AIGroupPtr group = TheAI->createGroup();
	if (group)
		for (Object *m : members)
			group->add(m);
	return group;
}

/// a team that gets one order. The group is made only for what still asks for one (Generals' group orders, by their switches)
class TeamOrder
{
public:
	explicit TeamOrder(const std::vector<Object *> &members) : m_members(members)
	{
		if (!RA3GroupOrders::withoutGroups())
			m_group = groupOf(m_members);
	}
	explicit operator bool() const { return m_group || !m_members.empty(); }
	AIGroupPtr operator->()
	{
		if (!m_group)
			m_group = groupOf(m_members);
		return m_group;
	}
	std::vector<ObjectID> ids() const
	{
		std::vector<ObjectID> ids;
		for (const Object *m : m_members)
			ids.push_back(m->getID());
		return ids;
	}
private:
	const std::vector<Object *> &m_members;
	AIGroupPtr m_group = nullptr;
};

/// 0x861C80: one place on the path for the whole team, the nearest to the middle of all its members
Waypoint *pathStartOfTeam(Team *team, const AsciiString &path)
{
	Coord3D middle = {0.0f, 0.0f, 0.0f};
	Int n = 0;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		if (it.cur())
		{
			middle.x += it.cur()->getPosition()->x;
			middle.y += it.cur()->getPosition()->y;
			++n;
		}
	if (n == 0 || !TheTerrainLogic)
		return nullptr;
	middle.x /= static_cast<Real>(n);
	middle.y /= static_cast<Real>(n);
	return TheTerrainLogic->getClosestWaypointOnPath(&middle, path);
}

/// 0x805640: every member's place in the team as it stands now (or none), for the orders "as a team"
void setTeamPlaces(const std::vector<Object *> &members, Bool keep)
{
	RA3GroupOrders::noteTeam(members);
	Coord3D middle = {0.0f, 0.0f, 0.0f};
	for (const Object *m : members)
	{
		middle.x += m->getPosition()->x / static_cast<Real>(members.size());
		middle.y += m->getPosition()->y / static_cast<Real>(members.size());
	}
	const FormationID id = keep ? TheAI->getNextFormationID() : NO_FORMATION_ID;
	for (Object *m : members)
	{
		Coord2D offset;
		offset.x = keep ? m->getPosition()->x - middle.x : 0.0f;
		offset.y = keep ? m->getPosition()->y - middle.y : 0.0f;
		m->setFormationID(id);
		m->setFormationOffset(offset);
	}
}

/// 0x57A480: along a path, everyone for himself, as a team, or as a team in its present formation
void followPath(Team *team, Waypoint *start, Bool asTeam, Bool inFormation)
{
	const std::vector<Object *> members = commandableMembers(team);
	if (!start || members.empty())
		return;
	if (asTeam || inFormation)
		setTeamPlaces(members, inFormation);
	for (Object *m : members)
	{
		if (asTeam || inFormation)
			m->getAIUpdateInterface()->aiFollowWaypointPathAsTeam(start, CMD_FROM_SCRIPT);
		else
			m->getAIUpdateInterface()->aiFollowWaypointPath(start, CMD_FROM_SCRIPT);
	}
}

void opTeamFollowWaypoints(const RA3ScriptAction *a)
{
	if (Team *team = resolveTeam(actStr(a, 0)))
		followPath(team, pathStartOfTeam(team, actStr(a, 1)), actBool(a, 2), actBool(a, 3));
}

void opTeamFollowWaypointsStartingAt(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	if (!team || !TheTerrainLogic)
		return;
	Waypoint *start = TheTerrainLogic->getWaypointByName(actStr(a, 4));
	followPath(team, start ? start : pathStartOfTeam(team, actStr(a, 1)), actBool(a, 2), actBool(a, 3));
}

/// 0x57A770
void opTeamFollowWaypointsExact(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	Waypoint *start = team ? pathStartOfTeam(team, actStr(a, 1)) : nullptr;
	const std::vector<Object *> members = commandableMembers(team);
	if (!start || members.empty())
		return;
	const Bool asTeam = actBool(a, 2);
	if (asTeam)
		setTeamPlaces(members, TRUE);
	for (Object *m : members)
	{
		if (asTeam)
			m->getAIUpdateInterface()->aiFollowWaypointPathExactAsTeam(start, CMD_FROM_SCRIPT);
		else
			m->getAIUpdateInterface()->aiFollowWaypointPathExact(start, CMD_FROM_SCRIPT);
	}
}

/// 0x57A600: fighting on the way
void opTeamAttackMoveFollowWaypoints(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	Waypoint *start = team ? pathStartOfTeam(team, actStr(a, 1)) : nullptr;
	const std::vector<Object *> members = commandableMembers(team);
	if (!start || members.empty())
		return;
	const Bool inFormation = actBool(a, 3), asTeam = actBool(a, 2) || inFormation;
	if (asTeam)
		setTeamPlaces(members, inFormation);
	for (Object *m : members)
	{
		if (asTeam)
			m->getAIUpdateInterface()->aiAttackFollowWaypointPathAsTeam(start, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		else
			m->getAIUpdateInterface()->aiAttackFollowWaypointPath(start, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
	}
}

/// 0x58ED70
void opNamedAttackFollowWaypoints(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	AIUpdateInterface *ai = u ? u->getAIUpdateInterface() : nullptr;
	Waypoint *start = ai && TheTerrainLogic ? TheTerrainLogic->getClosestWaypointOnPath(u->getPosition(), actStr(a, 1)) : nullptr;
	if (start)
		ai->aiAttackFollowWaypointPath(start, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// 0x579EE0: one order for the group, a place for everyone
void opMoveTeamTo(const RA3ScriptAction *a)
{
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	const std::vector<Object *> members = commandableMembers(resolveTeam(actStr(a, 0)));
	if (!wp || members.empty())
		return;
	for (Object *m : members)
	{
		applyReverseMoveIfArmed(m);
		state().lastScriptMoveGoals[m->getID()] = std::make_pair(*wp->getLocation(), TheGameLogic->getFrame());
	}
	if (TeamOrder group{members})
	{
		// (the order a player's click makes: 0x4F1220)
		if (RA3GroupOrders::teamsOwn())
			RA3GroupOrders::order(group.ids(), *wp->getLocation(), RA3GroupOrders::MOVE);
		else
			group->groupMoveToPosition(wp->getLocation(), FALSE, CMD_FROM_SCRIPT);
	}
}


/// 0x57A170, 0x58E720: one order; the units find their victims in the team by themselves
void opTeamAttackTeam(const RA3ScriptAction *a)
{
	if (const Team *victims = resolveTeam(actStr(a, 1)))
		for (Object *m : commandableMembers(resolveTeam(actStr(a, 0))))
			m->getAIUpdateInterface()->aiAttackTeam(victims, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

void opNamedAttackTeam(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	const Team *victims = resolveTeam(actStr(a, 1));
	if (AIUpdateInterface *ai = u && victims ? u->getAIUpdateInterface() : nullptr)
		ai->aiAttackTeam(victims, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// 0x58E780
void opTeamAttackNamed(const RA3ScriptAction *a)
{
	Object *victim = resolveUnit(actStr(a, 1));
	const std::vector<Object *> members = commandableMembers(resolveTeam(actStr(a, 0)));
	if (victim && !members.empty())
		if (TeamOrder group{members})
		{
			if (RA3GroupOrders::attacksOwn())
				RA3GroupOrders::attackNearestFirst(members, victim, CMD_FROM_SCRIPT);
			else
				group->groupAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
}

/// 0x592630, 0x592670: there is no attack in it: who can go into the target does (engineers, spies)
void enterIfAble(Object *u, Object *target)
{
	if (u && target && u->getAIUpdateInterface() && TheActionManager->canEnterObject(u, target, CMD_FROM_SCRIPT, DONT_CHECK_CAPACITY))
		u->getAIUpdateInterface()->aiEnter(target, CMD_FROM_SCRIPT);
}

/// 0x58EEF0: the original's does nothing (0x868E90 is a bare return)
void opNothing(const RA3ScriptAction *)
{
}

// ---- commands of the units

/// 0x7904E0: the command of that name among those the unit has now, given by a script
void runUnitCommand(Object *u, const AsciiString &name, Object *target, const Coord3D *place)
{
	if (!u || u->isDisabled() || !TheRA3LogicCommandSetStore)
		return;
	const RA3LogicCommandSet *set = TheRA3LogicCommandSetStore->findForObject(u);
	if (!set)
		return;
	const std::string wanted = RA3Tutorial::normalizeName(name.str());
	for (const RA3LogicCommand *command : set->getCommands())
	{
		if (!command || RA3Tutorial::normalizeName(command->getRawName().str()) != wanted)
			continue;
		RA3UIData::Command rc;
		if (!RA3UIData::command(command->getRawName().str(), rc))
			continue;
		AIUpdateInterface *ai = u->getAIUpdateInterface();
		if (rc.type == "SPECIAL_POWER")
		{
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(rc.power.c_str());
			RA3SpecialPowerModule *power = sp ? RA3ObjectExtension::specialPowerModule(u, sp) : nullptr;
			if (!power)
				continue;
			if (target)
				power->doSpecialPowerAtObject(target, COMMAND_FIRED_BY_SCRIPT);
			else if (place)
				power->doSpecialPowerAtLocation(place, INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
			else
				power->doSpecialPower(COMMAND_FIRED_BY_SCRIPT);
		}
		else if (rc.type == "EVACUATE")
		{
			if (ai && u->isKindOf(KINDOF_AIRCRAFT) && u->isAboveTerrain())
			{
				Coord3D below = *u->getPosition();
				below.z = TheTerrainLogic->getGroundHeight(below.x, below.y);
				ai->aiMoveToAndEvacuate(&below, CMD_FROM_SCRIPT);
			}
			else if (ai)
				ai->aiEvacuate(FALSE, CMD_FROM_SCRIPT);
			else if (ContainModuleInterface *contain = u->getContain())
				contain->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
		}
		else if (rc.type == "GARRISON_BUILDING" || rc.type == "CAPTURE_BUILDING")
		{
			if (ai && target)
				ai->aiEnter(target, CMD_FROM_SCRIPT);
		}
		else if (rc.type == "STOP")
		{
			if (ai)
				ai->aiIdle(CMD_FROM_SCRIPT);
		}
		else if (rc.type == "UNIT_BUILD")
		{
			const ThingTemplate *what = resolveThingTemplate(rc.object.c_str());
			ProductionUpdateInterface *production = u->getProductionUpdateInterface();
			if (what && production)
				production->queueCreateUnit(what, production->requestUniqueUnitID());
		}
		else if (rc.type == "OBJECT_UPGRADE" || rc.type == "PLAYER_UPGRADE")
		{
			const RA3UpgradeTemplate *upgrade = resolveUpgradeTemplate(rc.upgrade.c_str());
			RA3ProductionUpdate *production = RA3ProductionUpdate::of(u);
			if (upgrade && production)
				production->queueRA3Upgrade(upgrade);
		}
	}
}

/// 0x5982B0: so many of a hundred of the members that can use it
void opTeamPartCommand(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 1));
	if (!team || !TheRA3LogicCommandSetStore)
		return;
	const std::string wanted = RA3Tutorial::normalizeName(actStr(a, 2).str());
	std::vector<Object *> able;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		Object *u = it.cur();
		const RA3LogicCommandSet *set = u && !u->isDisabled() ? TheRA3LogicCommandSetStore->findForObject(u) : nullptr;
		if (!set)
			continue;
		for (const RA3LogicCommand *command : set->getCommands())
		{
			RA3UIData::Command rc;
			if (!command || RA3Tutorial::normalizeName(command->getRawName().str()) != wanted || !RA3UIData::command(command->getRawName().str(), rc))
				continue;
			const RA3SpecialPowerTemplate *sp = rc.type == "SPECIAL_POWER" ? resolveSpecialPowerTemplate(rc.power.c_str()) : nullptr;
			if (rc.type != "SPECIAL_POWER" || (sp && RA3ObjectExtension::specialPowerModule(u, sp)))
			{
				able.push_back(u);
				break;
			}
		}
	}
	const size_t count = static_cast<size_t>(std::max(0.0f, std::ceil(able.size() * actReal(a, 0, 100.0f) * 0.01f)));
	for (size_t i = 0; i < able.size() && i < count; ++i)
		runUnitCommand(able[i], actStr(a, 2), nullptr, nullptr);
}

/// 0x59A700, 0x597690: where the other one is, facing east; none when there is one of that name, or no such team
void opSpawnAtNamed(const RA3ScriptAction *a)
{
	const AsciiString &name = actStr(a, 0);
	const Object *at = unitOrRemains(actStr(a, 3));
	const ThingTemplate *what = resolveThingTemplate(actStr(a, 1).str());
	Team *team = resolveTeam(actStr(a, 2));
	if (!at || !what || !team || (name.isNotEmpty() && resolveUnit(name)))
		return;
	Object *obj = TheThingFactory->newObject(what, team);
	if (!obj)
		return;
	if (RA3ObjectExtension::purchasePriceOn() && obj->getControllingPlayer())
		RA3ObjectExtension::setPurchasePrice(obj, static_cast<Real>(what->calcCostToBuild(obj->getControllingPlayer())));
	obj->setPosition(at->getPosition());
	obj->setOrientation(0.0f);
	obj->setProducer(nullptr);
	MapScriptState &st = state();
	if (name.isNotEmpty() && name.compareNoCase("<This Object>") != 0)
	{
		const char *slash = strchr(name.str(), '/');
		const AsciiString own(slash && slash[1] ? slash + 1 : name.str());
		transferObjectName(own, obj);
		st.unitRefs[normalizeScriptKey(name)] = obj->getID();
		st.unitRefs[normalizeScriptKey(own)] = obj->getID();
	}
	st.populatedTeams.insert(team);
	if (team->getPrototype())
		st.createdTeamProtos.insert(team->getPrototype());
}

void opNamedCommand(const RA3ScriptAction *a)
{
	runUnitCommand(resolveUnit(actStr(a, 0)), actStr(a, 1), nullptr, nullptr);
}

void opNamedCommandAtWaypoint(const RA3ScriptAction *a)
{
	if (const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr)
		runUnitCommand(resolveUnit(actStr(a, 0)), actStr(a, 1), nullptr, wp->getLocation());
}

void opNamedCommandOnNamed(const RA3ScriptAction *a)
{
	if (Object *target = resolveUnit(actStr(a, 2)))
		runUnitCommand(resolveUnit(actStr(a, 0)), actStr(a, 1), target, nullptr);
}

void opTeamCommand(const RA3ScriptAction *a)
{
	for (Object *m : commandableMembers(resolveTeam(actStr(a, 0))))
		runUnitCommand(m, actStr(a, 1), nullptr, nullptr);
}

void opTeamCommandAtWaypoint(const RA3ScriptAction *a)
{
	if (const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr)
		for (Object *m : commandableMembers(resolveTeam(actStr(a, 0))))
			runUnitCommand(m, actStr(a, 1), nullptr, wp->getLocation());
}

// ---- into containers at once

/// 0x7B4B40, 0x573730: no question whether it fits; who is inside something stays there
Bool putInside(Object *passenger, Object *container)
{
	ContainModuleInterface *contain = container ? container->getContain() : nullptr;
	if (!passenger || !contain || passenger == container || passenger->getContainedBy())
		return FALSE;
	contain->addToContain(passenger);
	return TRUE;
}

std::vector<Object *> membersOf(Team *team)
{
	std::vector<Object *> members;
	if (team)
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			if (it.cur())
				members.push_back(it.cur());
	return members;
}

void opNamedGarrisonInstantly(const RA3ScriptAction *a)
{
	putInside(resolveUnit(actStr(a, 0)), resolveUnit(actStr(a, 1)));
}

void opTeamGarrisonInstantly(const RA3ScriptAction *a)
{
	Object *container = resolveUnit(actStr(a, 1));
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		putInside(m, container);
}

/// 0x58F710, 0x57B2B0: one to each container in turn
void opTeamGarrisonTeamInstantly(const RA3ScriptAction *a)
{
	const std::vector<Object *> containers = membersOf(resolveTeam(actStr(a, 1)));
	size_t next = 0;
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		for (size_t tries = 0; tries < containers.size(); ++tries)
		{
			Object *container = containers[next];
			next = (next + 1) % containers.size();
			if (putInside(m, container))
				break;
		}
}

// ---- players and teams

/// 0x56EA40: in the player's spell book; a power that is a building's own is not there (the original's)
void opPlayerPowerCountdown(const RA3ScriptAction *a)
{
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
	const Player *p = resolvePlayer(actStr(a, 0));
	const Object *book = p && sp ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr;
	if (RA3SpecialPowerModule *power = book ? RA3ObjectExtension::specialPowerModule(book, sp) : nullptr)
		power->setReadyFrame(TheGameLogic->getFrame() + static_cast<UnsignedInt>(std::max(0, actInt(a, 2, 0)) * LOGICFRAMES_PER_SECOND));
}

/// 0x583090: the players' upgrades only
void opGivePlayerUpgrade(const RA3ScriptAction *a)
{
	const RA3UpgradeTemplate *upgrade = resolveUpgradeTemplate(actStr(a, 1).str());
	if (upgrade && upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
		for (Player *p : playersOf(a, 0))
			RA3Player::of(p)->addRA3Upgrade(upgrade, RA3_UPGRADE_STATUS_COMPLETE);
}

/// 0x57AFF0, 0x847F90: the passengers get out first
void opTeamKill(const RA3ScriptAction *a)
{
	std::vector<ObjectID> ids;
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		if (!m->isEffectivelyDead())
		{
			ids.push_back(m->getID());
			if (ContainModuleInterface *contain = m->getContain())
				contain->removeAllContained(FALSE);
		}
	for (const ObjectID id : ids)
		if (Object *m = TheGameLogic->findObjectByID(id))
			if (!m->isEffectivelyDead())
				m->kill();
}

/// 0x597EA0: the team they come to is active from then on (and runs its own scripts, if it is new)
void opTeamMerge(const RA3ScriptAction *a)
{
	Team *to = resolveTeam(actStr(a, 1));
	Team *from = resolveTeam(actStr(a, 0));
	if (!from || !to || from == to)
		return;
	for (Object *m : membersOf(from))
	{
		m->setTeam(to);
		refreshObjectTeamAppearance(m);
	}
	to->setActive();
}

/// 0x57BBF0, 0x84EF50: of the players' only player 0's goes, by an oversight of the original's
void opTeamRemoveOverrides(const RA3ScriptAction *a)
{
	if (Team *team = resolveTeam(actStr(a, 0)))
	{
		team->removeOverrideTeamRelationship(TEAM_ID_INVALID);
		team->removeOverridePlayerRelationship(0);
	}
}

/// 0x591FA0: what the players have finished; an unknown type leaves the counter alone
void opOwnershipToCounter(const RA3ScriptAction *a)
{
	if (typeIsKnown(actStr(a, 0)))
		state().counters[variableKey(actStr(a, 2))].value = countOwned(playersOf(a, 1), actStr(a, 0));
}

/// 0x5986B0: the player's object of the type nearest to the team; it keeps its own name
void setNearestReference(const RA3ScriptAction *a, Bool unnamedOnly)
{
	Team *team = resolveTeam(actStr(a, 2));
	const Player *owner = resolvePlayer(actStr(a, 1));
	if (!team || !owner || actStr(a, 3).isEmpty())
		return;
	Coord3D middle = {0.0f, 0.0f, 0.0f};
	std::vector<Object *> alive;
	for (Object *m : membersOf(team))
		if (!m->isEffectivelyDead() && !m->isDestroyed())
			alive.push_back(m);
	for (const Object *m : alive)
	{
		middle.x += m->getPosition()->x / static_cast<Real>(alive.size());
		middle.y += m->getPosition()->y / static_cast<Real>(alive.size());
	}
	MapScriptState &st = state();
	const auto isReferred = [&st](ObjectID id)
	{
		return std::any_of(st.unitRefs.begin(), st.unitRefs.end(), [id](const std::pair<const std::string, ObjectID> &ref) { return ref.second == id; });
	};
	const Object *best = nullptr;
	Real nearest = 0.0f;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != owner || obj->getContainedBy() || obj->isDestroyed() || !objectMatchesTypeOrList(obj, actStr(a, 0)))
			continue;
		if (unnamedOnly && (obj->getName().isNotEmpty() || isReferred(obj->getID())))
			continue;
		const Real dx = obj->getPosition()->x - middle.x, dy = obj->getPosition()->y - middle.y;
		if (!best || dx * dx + dy * dy < nearest)
		{
			best = obj;
			nearest = dx * dx + dy * dy;
		}
	}
	if (best)
		st.unitRefs[normalizeScriptKey(actStr(a, 3))] = best->getID();
}

// ---- the map

PlayerMaskType maskOf(const std::vector<Player *> &players)
{
	PlayerMaskType mask = 0;
	for (const Player *p : players)
		mask |= p->getPlayerMask();
	return mask;
}

/// 0x5842B0: seen once, then under the fog again
void opRevealAtWaypoint(const RA3ScriptAction *a)
{
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 0)) : nullptr;
	const PlayerMaskType mask = maskOf(playersOf(a, 2));
	if (!wp || mask == 0)
		return;
	ThePartitionManager->doShroudReveal(wp->getLocation()->x, wp->getLocation()->y, actReal(a, 1, 0.0f), mask);
	ThePartitionManager->undoShroudReveal(wp->getLocation()->x, wp->getLocation()->y, actReal(a, 1, 0.0f), mask);
}

/// 0x598400, 0x5957E0: a name stands for the first place it was given to, and that is revealed again
void opRevealPermanently(const RA3ScriptAction *a)
{
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 0)) : nullptr;
	const PlayerMaskType mask = maskOf(playersOf(a, 2));
	if (!wp || mask == 0)
		return;
	NamedShroudReveal reveal;
	reveal.x = wp->getLocation()->x;
	reveal.y = wp->getLocation()->y;
	reveal.radius = actReal(a, 1, 0.0f);
	reveal.playerMask = mask;
	const NamedShroudReveal &first = state().namedReveals.emplace(toLowerStr(actStr(a, 3).str()), reveal).first->second;
	ThePartitionManager->doShroudReveal(first.x, first.y, first.radius, first.playerMask);
}

/// 0x598440, 0x5957E0: an area is seen from now on; a name used again shows the first area once more
void opRevealAreaPermanently(const RA3ScriptAction *a)
{
	NamedShroudReveal reveal;
	reveal.area = actStr(a, 0);
	reveal.playerMask = maskOf(playersOf(a, 1));
	if (reveal.playerMask != 0 && resolveTriggerArea(reveal.area))
		lookAtArea(state().namedReveals.emplace(toLowerStr(actStr(a, 2).str()), reveal).first->second, TRUE);
}

/// 0x5564C0: how long a place stays seen after the last who saw it
void opReshroudTime(const RA3ScriptAction *a)
{
	const Real seconds = actReal(a, 0, 0.0f);
	if (seconds >= 0.0f)
		TheWritableGlobalData->m_unlookPersistDuration = static_cast<UnsignedInt>(seconds * LOGICFRAMES_PER_SECOND);
}

/// 0x559670, 0x557060: eight seconds, in which no script runs any more (0x5AF510)
void opDefeat(const RA3ScriptAction *)
{
	MapScriptState &st = state();
	st.scriptResult = "defeat";
	if (st.pendingExitFrame == 0)
	{
		st.pendingExitFrame = TheGameLogic->getFrame() + 8 * LOGICFRAMES_PER_SECOND;
		st.scriptsStopped = TRUE;
	}
}

// ---- things and teams made and handed over

/// 0x552920: a building out of nothing: its player's default team's, and it unpacks by itself
Object *buildNow(const ThingTemplate *what, Coord3D pos, Real angle, Player *owner)
{
	Object *obj = TheThingFactory->newObject(what, owner->getDefaultTeam(), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
	if (!obj)
		return nullptr;
	if (RA3ObjectExtension::purchasePriceOn())
		RA3ObjectExtension::setPurchasePrice(obj, static_cast<Real>(what->calcCostToBuild(owner)));
	obj->setProducer(nullptr);
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	obj->setPosition(&pos);
	obj->setOrientation(angle);
	RA3WeaponStatuses::set(obj, "PLACED_BY_PLAYER", TRUE);
	TheTerrainLogic->flattenTerrain(obj);
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	obj->setPosition(&pos);
	RA3BuildabilityGrid::settleOnWater(obj);
	TheAI->pathfinder()->addObjectToPathfindMap(obj);
	owner->onStructureCreated(nullptr, obj);
	if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(obj))
		unpack->begin(nullptr, 0, RA3StructureUnpackUpdate::RA3_FULLHP_OTHER);
	else
		RA3StructureUnpackUpdate::complete(obj, nullptr);
	notifyObjectReady(obj);
	return obj;
}

/// 0x84F1C0: the middle of a team, its squads' bodies left out; the map's corner for an empty one
Coord3D middleOf(const std::vector<Object *> &members)
{
	Coord3D middle = {0.0f, 0.0f, 0.0f};
	Int n = 0;
	for (const Object *m : members)
		if (!objectMatchesKindOfName(m, "HORDE"))
		{
			middle.x += m->getPosition()->x;
			middle.y += m->getPosition()->y;
			middle.z += m->getPosition()->z;
			++n;
		}
	if (n > 0)
	{
		middle.x /= static_cast<Real>(n);
		middle.y /= static_cast<Real>(n);
		middle.z /= static_cast<Real>(n);
	}
	return middle;
}

/// 0x996960: the nearest of a type on the map (not one inside something); of a list's types, the nearest of each compared (3D)
Object *nearestOfType(const Coord3D &from, const AsciiString &typeOrList, const Player *owner = nullptr)
{
	const auto nearestOne = [&from, owner](const AsciiString &type)
	{
		Object *best = nullptr;
		Real nearest = 0.0f;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getContainedBy() || obj->isDestroyed() || (owner && obj->getControllingPlayer() != owner) || !objectMatchesTypeOrList(obj, type))
				continue;
			const Real dx = obj->getPosition()->x - from.x, dy = obj->getPosition()->y - from.y;
			if (!best || dx * dx + dy * dy < nearest)
			{
				best = obj;
				nearest = dx * dx + dy * dy;
			}
		}
		return best;
	};
	if (!isObjectListName(typeOrList))
		return nearestOne(typeOrList);
	Object *best = nullptr;
	Real nearest = 0.0f;
	const auto list = state().objectLists.find(toLowerStr(typeOrList.str()));
	if (list != state().objectLists.end())
		for (const std::string &type : list->second)
			if (Object *obj = nearestOne(AsciiString(type.c_str())))
			{
				const Real dx = obj->getPosition()->x - from.x, dy = obj->getPosition()->y - from.y, dz = obj->getPosition()->z - from.z;
				if (!best || dx * dx + dy * dy + dz * dz < nearest)
				{
					best = obj;
					nearest = dx * dx + dy * dy + dz * dz;
				}
			}
	return best;
}

/// 0x5978B0: nothing for a name someone alive has, nor without the team
void createOnTeamAt(const AsciiString &name, const ThingTemplate *what, Team *team, const Coord3D &pos, Real angle)
{
	Player *owner = team ? team->getControllingPlayer() : nullptr;
	if (!what || !owner || !TheTerrainLogic)
		return;
	if (name.isNotEmpty())
	{
		const Object *holder = resolveUnit(name);
		if (holder && !holder->isEffectivelyDead())
			return;
	}
	Object *obj = nullptr;
	if (what->isKindOf(KINDOF_STRUCTURE))
		obj = buildNow(what, pos, angle, owner);
	else if ((obj = TheThingFactory->newObject(what, team)) != nullptr)
	{
		if (RA3ObjectExtension::purchasePriceOn())
			RA3ObjectExtension::setPurchasePrice(obj, static_cast<Real>(what->calcCostToBuild(owner)));
		obj->setProducer(nullptr);
		obj->setPosition(&pos);
		obj->setOrientation(angle);
	}
	if (!obj)
		return;
	MapScriptState &st = state();
	if (name.isNotEmpty())
	{
		const char *slash = strchr(name.str(), '/');
		const AsciiString clean(slash && slash[1] ? slash + 1 : name.str());
		transferObjectName(clean, obj);
		st.unitRefs[normalizeScriptKey(name)] = obj->getID();
		st.unitRefs[normalizeScriptKey(clean)] = obj->getID();
	}
	st.populatedTeams.insert(obj->getTeam());
	if (team->getPrototype())
		st.createdTeamProtos.insert(team->getPrototype());
	if (!what->isKindOf(KINDOF_STRUCTURE))
	{
		notifyObjectReady(obj);
		st.lastCreated = obj->getID();		// (Uprising, 0x5A1CB2)
	}
}

/// ... a place that is no waypoint is a type of thing
void createOnTeam(const AsciiString &name, const AsciiString &type, const AsciiString &teamName, const AsciiString &place, Real angle)
{
	Team *team = resolveTeam(teamName);
	if (!team || !TheTerrainLogic)
		return;
	if (const Waypoint *wp = TheTerrainLogic->getWaypointByName(place))
		createOnTeamAt(name, resolveThingTemplate(type.str()), team, *wp->getLocation(), angle);
	else if (const Object *at = nearestOfType(middleOf(membersOf(team)), place))
		createOnTeamAt(name, resolveThingTemplate(type.str()), team, *at->getPosition(), angle);
}

/// 0x58D880, 0x58F5C0: to a team as it is, whatever it does; a garrisoned building stays with it when it is empty again (0x6D67D0)
void handOver(Object *obj, Team *team)
{
	if (!obj || !team)
		return;
	if (RA3GarrisonContain *garrison = dynamic_cast<RA3GarrisonContain *>(obj->getContain()))
		garrison->setOriginalTeam(team);
	++s_handingOver;
	obj->setTeam(team);
	--s_handingOver;
	refreshObjectTeamAppearance(obj);
}

/// 0x7AECB0: what is inside goes along; it stops, unless it garrisons
void handPassengersTo(Object *container, Team *team)
{
	const ContainModuleInterface *contain = container->getContain();
	const ContainedItemsList *items = contain ? contain->getContainedItemsList() : nullptr;
	if (!items)
		return;
	const std::vector<Object *> inside(items->begin(), items->end());
	for (Object *p : inside)
	{
		p->setTeam(team);
		refreshObjectTeamAppearance(p);
		if (p->getAIUpdateInterface() && !contain->isGarrisonable())
			p->getAIUpdateInterface()->aiIdle(CMD_FROM_AI);
		handPassengersTo(p, team);
	}
}

/// 0x84EEA0, 0x84ED60
void teamRelationSet(Team *team)
{
	for (Object *m : membersOf(team))
		if (!m->isEffectivelyDead())
			handPassengersTo(m, team);
}

void opTeamRelationToPlayer(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const Player *p = resolvePlayer(actStr(a, 1));
	if (team && p && a->getNumParameters() >= 3)
	{
		team->setOverridePlayerRelationship(p->getPlayerIndex(), parseScriptRelation(a->getParameter(2)));
		teamRelationSet(team);
	}
}

void opTeamRelationToTeam(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const Team *other = resolveTeam(actStr(a, 1));
	if (team && other && a->getNumParameters() >= 3)
	{
		team->setOverrideTeamRelationship(other->getID(), parseScriptRelation(a->getParameter(2)));
		teamRelationSet(team);
	}
}

/// 0x853E90
void opTeamTransferToPlayer(const RA3ScriptAction *a)
{
	Player *p = resolvePlayer(actStr(a, 1));
	Team *to = p ? p->getDefaultTeam() : nullptr;
	if (!to)
		return;
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
	{
		const Player *owner = m->getControllingPlayer();
		if (m->getContainedBy() || RA3StructureUnpackUpdate::ra3UnderConstruction(m) || m->testStatus(OBJECT_STATUS_SOLD)
			|| (owner && (owner->getDefaultTeam() == to || RA3Player::of(owner)->getRA3SpellBook() == m->getID())))
			continue;
		m->setTeam(to);
		refreshObjectTeamAppearance(m);
		handPassengersTo(m, to);
		AIUpdateInterface *ai = m->getAIUpdateInterface();
		if (ai && !ai->isIdle() && !ai->getSupplyTruckAIInterface() && !objectMatchesKindOfName(m, "SKIP_IDLE_WHEN_CAPTURED"))
			ai->aiIdle(CMD_FROM_AI);
	}
}

/// 0x852670: his upgrades and his money too
void opPlayerTransfer(const RA3ScriptAction *a)
{
	Player *from = resolvePlayer(actStr(a, 0)), *to = resolvePlayer(actStr(a, 1));
	if (!from || !to || from == to || !to->getDefaultTeam())
		return;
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

/// 0x58F0B0: no order at all: the player's computer may use it from now on, if he has one
void opNamedHunt(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	Player *owner = u && u->getAIUpdateInterface() ? u->getControllingPlayer() : nullptr;
	if (RA3AIPlayer *computer = owner ? RA3AIPlayer::of(owner) : nullptr)
	{
		u->setTeam(owner->getDefaultTeam());
		computer->transferUnit(u, TRUE);
	}
}

/// 0x57AA00: only a computer's team hunts
void opTeamHunt(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	if (!team)
		return;
	for (Object *m : membersOf(team))
		m->setModelConditionState(MODELCONDITION_MARKED_FOR_HUNT_TACTIC);
	if (RA3AIPlayer *computer = RA3AIPlayer::of(team->getControllingPlayer()))
		computer->huntWith(team);
}

/// 0x592900: what is protected lives on
void opKillAllInArea(const RA3ScriptAction *a)
{
	const std::vector<Player *> players = playersOf(a, 0);
	PolygonTrigger *area = resolveTriggerArea(actStr(a, 1));
	if (!area)
		return;
	std::vector<ObjectID> ids;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (!obj->isEffectivelyDead() && std::find(players.begin(), players.end(), obj->getControllingPlayer()) != players.end()
			&& isPointInsideTrigger(*obj->getPosition(), area))
			ids.push_back(obj->getID());
	for (const ObjectID id : ids)
		if (Object *obj = TheGameLogic->findObjectByID(id))
			if (!obj->isEffectivelyDead())
				obj->kill();
}

/// 0x54B120: once a frame at most; made when the frame is done
void opAutoSave(const RA3ScriptAction *a)
{
	state().saveAsked = actStr(a, 0);
}

/// 0x592330, 0x745940
void teleport(Object *obj, const Waypoint *wp)
{
	if (!obj || !wp)
		return;
	obj->setPosition(wp->getLocation());
	if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
	{
		ai->aiIdle(CMD_FROM_AI);
		ai->destroyPath();
	}
	if (PhysicsBehavior *physics = obj->getPhysics())
		physics->resetDynamicPhysics();
}

/// 0x745940: all at the very place
void opTeamTeleport(const RA3ScriptAction *a)
{
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		teleport(m, wp);
}

/// (LocomotorTemplate +104) whether a unit keeps its place when its team attacks together
Bool keepsFormation(const Object *obj)
{
	const RA3Locomotor *how = RA3AIUpdateInterface::of(obj) ? RA3AIUpdateInterface::of(obj)->getRA3CurLocomotor() : nullptr;
	const Sage::XmlView data = how ? RA3AI::findOther("LocomotorTemplate", how->getTemplateName().str()) : Sage::XmlView();
	return data.valid() && data.integer("FormationPriority") != 0;
}

/// 0x57A080: to the team's home, or its middle when the map gives it none (0x83DC20); more than one as they stand, when they can
/// GGC_RA3_TEAMMOVE_OLD=1: nothing
void opMoveTeamHome(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	std::vector<Object *> members = commandableMembers(team);
	if (members.empty() || !RA3GroupOrders::teamsOwn())
		return;
	const std::vector<Object *> all = membersOf(team);
	const TeamTemplateInfo *info = team->getPrototype()->getTemplateInfo();
	Coord3D home = info->m_homeLocation;
	if (!info->m_hasHomeLocation)
	{
		home.zero();
		for (const Object *m : all)
			home.add(*m->getPosition());
		home.scale(1.0f / static_cast<Real>(all.size()));
	}
	if (TeamOrder group{members})
		if (all.size() <= 1 || !RA3GroupOrders::sendAsTheyStand(members, home, FALSE, CMD_FROM_SCRIPT))
			RA3GroupOrders::send(members, home, FALSE, CMD_FROM_SCRIPT);
}

/// 0x579F90: one goes there; several (0x82C290) with one that keeps its place among them go as they stand, the places turned
/// by the way they go (0x805040); else (0x82CCD0) all to the point, those that cannot attack without looking for targets
void opTeamAttackMove(const RA3ScriptAction *a)
{
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	const std::vector<Object *> members = commandableMembers(resolveTeam(actStr(a, 0)));
	if (!wp || members.empty())
		return;
	const Coord3D to = *wp->getLocation();
	if (RA3GroupOrders::teamsOwn())
	{
		std::vector<Object *> going = members;
		if (membersOf(resolveTeam(actStr(a, 0))).size() > 1 && RA3GroupOrders::sendAsTheyStand(going, to, TRUE, CMD_FROM_SCRIPT))
			return;
		for (Object *m : going)
			if (m->isAbleToAttack())
				m->getAIUpdateInterface()->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else
				m->getAIUpdateInterface()->aiMoveToPosition(&to, CMD_FROM_SCRIPT);
		return;
	}
	const Coord3D middle = middleOf(members);
	const Bool together = members.size() > 1 && std::any_of(members.begin(), members.end(), keepsFormation);
	const Real dx = to.x - middle.x, dy = to.y - middle.y;
	const Real length = sqrtf(dx * dx + dy * dy);
	const Real along = length > 0.01f ? dx / length : 1.0f, across = length > 0.01f ? dy / length : 0.0f;
	for (Object *m : members)
	{
		Coord3D place = to;
		if (together && keepsFormation(m))
		{
			const Real x = m->getPosition()->x - middle.x, y = m->getPosition()->y - middle.y;
			place.x += x * along - y * across;
			place.y += x * across + y * along;
		}
		if (m->isAbleToAttack())
			m->getAIUpdateInterface()->aiAttackMoveToPosition(&place, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		else
			m->getAIUpdateInterface()->aiMoveToPosition(&place, CMD_FROM_SCRIPT);
	}
}

/// 0x584D80: from where the team's first member stands, one of exactly that type (or of the list's), of these players
void opTeamAttackMoveToNearest(const RA3ScriptAction *a)
{
	const std::vector<Object *> members = membersOf(resolveTeam(actStr(a, 0)));
	const std::vector<Player *> owners = playersOf(a, 2);
	if (members.empty() || (owners.empty() && actStr(a, 2).isNotEmpty()))
		return;
	const Coord3D from = *members.front()->getPosition();
	const Object *best = nullptr;
	Real nearest = 0.0f;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getContainedBy() || obj->isDestroyed() || !isExactlyOfType(obj, actStr(a, 1))
			|| (actStr(a, 2).isNotEmpty() && std::find(owners.begin(), owners.end(), obj->getControllingPlayer()) == owners.end()))
			continue;
		const Real dx = obj->getPosition()->x - from.x, dy = obj->getPosition()->y - from.y;
		if (!best || dx * dx + dy * dy < nearest)
		{
			best = obj;
			nearest = dx * dx + dy * dy;
		}
	}
	if (!best)
		return;
	const Coord3D to = *best->getPosition();
	for (Object *m : members)
		if (m->getAIUpdateInterface())
			m->getAIUpdateInterface()->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// 0x57D700
void opTeamMoveToNearest(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const std::vector<Object *> members = commandableMembers(team);
	std::vector<Object *> counted;
	for (Object *m : members)
		if (!m->isEffectivelyDead() && m->isSelectable())
			counted.push_back(m);
	const Object *target = members.empty() ? nullptr : nearestOfType(middleOf(counted), actStr(a, 1));
	if (target)
		if (TeamOrder group{members})
		{
			if (RA3GroupOrders::teamsOwn())
				RA3GroupOrders::send(members, *target->getPosition(), FALSE, CMD_FROM_SCRIPT);
			else
				group->groupMoveToPosition(target->getPosition(), FALSE, CMD_FROM_SCRIPT);
		}
}

/// 0x57B3F0: the infantry fills one building after the other, the nearest to the first member first
void opTeamGarrisonNearest(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const std::vector<Object *> members = membersOf(team);
	if (members.empty())
		return;
	const Coord3D from = *members.front()->getPosition();
	std::vector<std::pair<Real, Object *>> buildings;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const ContainModuleInterface *contain = obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead() ? obj->getContain() : nullptr;
		if (!contain || !contain->isGarrisonable() || RA3WeaponStatuses::isOn(obj, "NOT_IN_WORLD"))
			continue;
		if (obj->getControllingPlayer() != team->getControllingPlayer()
			&& (contain->getContainCount() != 0 || team->getRelationship(obj->getTeam()) != NEUTRAL))
			continue;
		const Real dx = obj->getPosition()->x - from.x, dy = obj->getPosition()->y - from.y;
		buildings.push_back(std::make_pair(dx * dx + dy * dy, obj));
	}
	std::stable_sort(buildings.begin(), buildings.end(),
		[](const std::pair<Real, Object *> &x, const std::pair<Real, Object *> &y) { return x.first < y.first; });
	size_t at = 0;
	Int free = -1;
	for (Object *m : members)
	{
		if (!m->isKindOf(KINDOF_INFANTRY) || objectMatchesKindOfName(m, "NO_GARRISON") || !m->getAIUpdateInterface())
			continue;
		while (at < buildings.size())
		{
			const ContainModuleInterface *contain = buildings[at].second->getContain();
			if (free < 0)
				free = contain->getContainMax() - static_cast<Int>(contain->getContainCount());
			if (free > 0)
				break;
			++at;
			free = -1;
		}
		if (at >= buildings.size())
			return;
		m->getAIUpdateInterface()->aiEnter(buildings[at].second, CMD_FROM_SCRIPT);
		--free;
	}
}

/// 0x5984F0: the name stands for it from now on; it is given none
void opTeamNearestToReference(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 1));
	const Player *owner = team ? team->getControllingPlayer() : nullptr;
	if (!owner || actStr(a, 2).isEmpty())
		return;
	if (const Object *best = nearestOfType(middleOf(membersOf(team)), actStr(a, 0), owner))
		state().unitRefs[normalizeScriptKey(actStr(a, 2))] = best->getID();
}

/// 0x591FA0 with the dead ones that are still there
void opOwnershipWithDeadToCounter(const RA3ScriptAction *a)
{
	if (!typeIsKnown(actStr(a, 0)))
		return;
	const std::vector<Player *> players = playersOf(a, 1);
	Int n = 0;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (std::find(players.begin(), players.end(), obj->getControllingPlayer()) != players.end()
			&& !RA3StructureUnpackUpdate::ra3UnderConstruction(obj) && !RA3WeaponStatuses::isOn(obj, "CLONED") && objectMatchesTypeOrList(obj, actStr(a, 0)))
			++n;
	state().counters[variableKey(actStr(a, 2))].value = n;
}

/// 0x584220, 0x57B170, 0x5841B0: only the permission (717540); the stance stays
void allowAutoAcquire(std::set<ObjectID> &allowed, ObjectID id, Bool on)
{
	if (on)
		allowed.insert(id);
	else
		allowed.erase(id);
}

void opUnitAllowAutoAcquire(const RA3ScriptAction *a)
{
	if (const Object *u = resolveUnit(actStr(a, 0)))
		allowAutoAcquire(state().autoAcquireUnits, u->getID(), actBool(a, 1, TRUE));
}

void opTeamAllowAutoAcquire(const RA3ScriptAction *a)
{
	for (const Object *m : membersOf(resolveTeam(actStr(a, 0))))
		allowAutoAcquire(state().autoAcquireUnits, m->getID(), actBool(a, 1, TRUE));
}

void opPlayerAllowAutoAcquire(const RA3ScriptAction *a)
{
	for (const Player *p : playersOf(a, 0))
	{
		if (actBool(a, 1, TRUE))
			state().autoAcquirePlayers.insert(p->getPlayerIndex());
		else
			state().autoAcquirePlayers.erase(p->getPlayerIndex());
	}
}

// ---- the camera

Int milliseconds(Real seconds)
{
	return static_cast<Int>(std::round(std::max(0.0f, seconds) * 1000.0f));
}

/// 0x559780, 0x5E5510: to a waypoint, or to one of the map's cameras as it was set up there
void moveCamera(const AsciiString &place, Real seconds, Real easeIn, Real easeOut)
{
	const NamedCamera *camera = findNamedCamera(place);
	const Waypoint *wp = !camera && TheTerrainLogic ? TheTerrainLogic->getWaypointByName(place) : nullptr;
	if (!TheTacticalView || (!camera && !wp))
		return;
	const Int ms = milliseconds(seconds);
	const Real in = std::max(0.0f, easeIn) * 1000.0f, out = std::max(0.0f, easeOut) * 1000.0f;
	TheTacticalView->stopDoingScriptedCamera();
	TheTacticalView->setCameraLock(INVALID_ID);
	TheTacticalView->moveCameraTo(camera ? &camera->lookAt : wp->getLocation(), ms, 0, FALSE, in, out);
	if (!camera)
		return;
	if (ms < 1)
		TheTacticalView->setAngle(camera->yaw);
	else
	{
		Coord3D ahead;
		ahead.x = camera->lookAt.x - std::sin(camera->yaw) * 100000.0f;
		ahead.y = camera->lookAt.y + std::cos(camera->yaw) * 100000.0f;
		ahead.z = 0.0f;
		TheTacticalView->cameraModLookToward(&ahead);
	}
	TheTacticalView->zoomCamera(camera->zoom, ms, in, out);
	TheTacticalView->pitchCamera(camera->pitch, ms, in, out);
}

void opMoveCamera(const RA3ScriptAction *a)
{
	moveCamera(actStr(a, 0), actReal(a, 1, 0.0f), actReal(a, 3, 0.0f), actReal(a, 4, 0.0f));
}

/// 0x582F20: the same for one player
void opPlayerMoveCamera(const RA3ScriptAction *a)
{
	for (const Player *p : playersOf(a, 0))
		if (p->isLocalPlayer())
			moveCamera(actStr(a, 1), actReal(a, 2, 0.0f), actReal(a, 4, 0.0f), actReal(a, 5, 0.0f));
}

/// 0x559840: only with both waypoints; the zoom and the pitch are of the greatest and the default ones
void opSetupCamera(const RA3ScriptAction *a)
{
	const Waypoint *at = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 0)) : nullptr;
	const Waypoint *toward = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 3)) : nullptr;
	if (!at || !toward || !TheTacticalView)
		return;
	Coord3D face = *toward->getLocation();
	TheTacticalView->moveCameraTo(at->getLocation(), 0, 0, TRUE, 0.0f, 0.0f);
	TheTacticalView->cameraModLookToward(&face);
	TheTacticalView->cameraModFinalPitch(actReal(a, 2, 1.0f), 0.0f, 0.0f);
	TheTacticalView->cameraModFinalZoom(actReal(a, 1, 1.0f), 0.0f, 0.0f);
}

/// 0x556140
void opRotateCamera(const RA3ScriptAction *a)
{
	if (TheTacticalView)
		TheTacticalView->rotateCamera(actReal(a, 0, 0.0f), milliseconds(actReal(a, 1, 0.0f)), actReal(a, 2, 0.0f) * 1000.0f, actReal(a, 3, 0.0f) * 1000.0f);
}

/// 0x556060
void opPitchCamera(const RA3ScriptAction *a)
{
	if (TheTacticalView)
		TheTacticalView->pitchCamera(actReal(a, 0, 1.0f), milliseconds(actReal(a, 1, 0.0f)), actReal(a, 2, 0.0f) * 1000.0f, actReal(a, 3, 0.0f) * 1000.0f);
}

/// 0x584540: nothing stays selected, and the computers hold their powers back
void opDisableInput(const RA3ScriptAction *)
{
	const ScriptSelects free(state().selectionLocked);		// (Uprising) 0x58D760: its DESELECT (0x5870E0), locked or not
	if (TheInGameUI)
		TheInGameUI->deselectAllDrawables();
	state().computerPowersPaused = TRUE;
	RA3Tutorial::setInputDisabled(true);
}

/// 0x57B260
void opEnableInput(const RA3ScriptAction *)
{
	state().computerPowersPaused = FALSE;
	RA3Tutorial::setInputDisabled(false);
}

// ---- the mission's objectives and hot spots

/// a script's second parameter as a place; false: there is no such thing
bool linkOf(const RA3ScriptAction *a, Bool waypoint, RA3Tutorial::MissionLink &out)
{
	if (waypoint)
	{
		const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (wp)
		{
			out.hasPos = true;
			out.pos = *wp->getLocation();
		}
		return wp != nullptr;
	}
	const Object *u = resolveUnit(actStr(a, 1));
	if (u)
		out.objectId = u->getID();
	return u != nullptr;
}

/// 0x592510, 0x559ED0, 0x56EE30
void linkObjective(const RA3ScriptAction *a, Bool waypoint, Bool withCategory)
{
	RA3Tutorial::MissionLink link;
	if (!linkOf(a, waypoint, link))
		return;
	const Bool on = actBool(a, 2, TRUE);
	if (on && withCategory && actStr(a, 3).isNotEmpty())
		RA3Tutorial::setObjectiveCategory(actStr(a, 0).str(), actStr(a, 3).str());
	RA3Tutorial::setObjectiveLink(actStr(a, 0).str(), link, on != FALSE);
}

/// 0x592A90
void linkHotSpot(const RA3ScriptAction *a, Bool waypoint)
{
	RA3Tutorial::MissionLink link;
	if (linkOf(a, waypoint, link))
		RA3Tutorial::setHotSpotLink(actStr(a, 0).str(), link, actBool(a, 2, TRUE) != FALSE);
}

// ---- what is said and shown, one after the other

/// 0x53C500, 0x536060: at the end of EVA's queue, which is switched on for it; a sound that does not exist is not queued
void queueSpeech(const AsciiString &name, Bool movie, const AsciiString &subtitle = AsciiString::TheEmptyString, Real subtitleSeconds = 0.0f)
{
	if (name.isEmpty() || (!movie && TheAudio && !TheAudio->findAudioEventInfo(name)))
		return;
	if (TheEva && !TheEva->isEvaEnabled())
		TheEva->setEvaEnabled(TRUE);
	MapScriptState &st = state();
	MapScriptState::Speech speech;
	speech.name = name;
	speech.subtitle = subtitle;
	speech.subtitleSeconds = subtitleSeconds;
	speech.movie = movie;
	st.speeches.push_back(speech);
	if (!movie)
		st.audioEndFrames[toLowerStr(name.str())] = 0xFFFFFFFFu;	// (0x5958E0: not finished from now on)
}

/// whether the line or the film that is on goes on. Without a sound to hear (no graphics, no device) for its length
Bool speechGoesOn()
{
	MapScriptState &st = state();
	if (st.speech.movie)
		return RA3Tutorial::state().radarMoviePlaying;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (st.speechHandle != 0 && TheAudio && TheAudio->isCurrentlyPlaying(st.speechHandle))
	{
		st.speechHeard = TRUE;
		return TRUE;
	}
	return !st.speechHeard && now < st.audioEndFrames[toLowerStr(st.speech.name.str())];
}

/// 0x539760, once a frame: the next one when EVA is on and nobody speaks
void updateSpeeches()
{
	MapScriptState &st = state();
	if (st.speech.name.isNotEmpty())
	{
		if (speechGoesOn())
			return;
		if (!st.speech.movie)
			st.audioEndFrames[toLowerStr(st.speech.name.str())] = TheGameLogic->getFrame();
		st.speech = MapScriptState::Speech();
	}
	if (st.speeches.empty() || (TheEva && (!TheEva->isEvaEnabled() || TheEva->isSpeaking())))
		return;
	st.speech = st.speeches.front();
	st.speeches.erase(st.speeches.begin());
	st.speechStart = TheGameLogic->getFrame();
	st.speechHandle = 0;
	st.speechHeard = FALSE;
	const AsciiString name = st.speech.name;
	trace(st.speech.movie ? "movie" : "speech", "", name);
	if (st.speech.movie)
	{
		RA3Tutorial::playRadarMovie(name.str());
		return;
	}
	notifyAudioPlayed(name);
	RA3AudioSettings4::notifyEvaEventPlayed(name.str(), nullptr);
	if (st.speech.subtitle.isNotEmpty())
	{
		// (SettingsCommon.xml, UISubtitleDisplay: HoldTime 20 s)
		const Real seconds = st.speech.subtitleSeconds > 0.0f ? st.speech.subtitleSeconds : 20.0f;
		RA3Tutorial::showSubtitle(st.speech.subtitle.str(), static_cast<UnsignedInt>(std::ceil(seconds * LOGICFRAMES_PER_SECOND)));
	}
	if (TheAudio)
	{
		AudioEventRTS sound(name);
		sound.setIsLogicalAudio(TRUE);
		if (ThePlayerList && ThePlayerList->getLocalPlayer())
			sound.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
		st.speechHandle = TheAudio->addAudioEvent(&sound);
	}
}

void opSpeech(const RA3ScriptAction *a)
{
	queueSpeech(actStr(a, 0), FALSE);
}

void opSpeechWithSubtitle(const RA3ScriptAction *a)
{
	queueSpeech(actStr(a, 0), FALSE, actStr(a, 1), actReal(a, 2, 0.0f));
}

/// 0x59A7D0, 0x5563F0
void opMovie(const RA3ScriptAction *a)
{
	queueSpeech(actStr(a, 0), TRUE);
}

// ---- small ones

/// 0x58F2F0: also what is left of a dead one
void opNamedDelete(const RA3ScriptAction *a)
{
	if (Object *u = unitOrRemains(actStr(a, 0)))
		TheGameLogic->destroyObject(u);
}

/// 0x584960: by the first of the players that has the power
void firePowerAt(const RA3ScriptAction *a, const RA3SpecialPowerTemplate *sp, const Coord3D &at)
{
	for (const Player *p : playersOf(a, 0))
		if (RA3SpecialPowerModule *power = scriptPowerOf(p, sp))
		{
			power->doSpecialPowerAtLocation(&at, INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
			return;
		}
}

/// 0x58FDD0: at the nearest to the middle of the team that one of the owners has
void opFirePowerOnNearest(const RA3ScriptAction *a)
{
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
	Team *team = resolveTeam(actStr(a, 3));
	if (!sp || !team)
		return;
	const Coord3D middle = middleOf(membersOf(team));
	for (const Player *owner : playersOf(a, 4))
		if (const Object *target = nearestOfType(middle, actStr(a, 2), owner))
		{
			firePowerAt(a, sp, *target->getPosition());
			return;
		}
}

/// 0x806450: what a player has round a place is worth, less the further off it is; a headquarters and what is very dear a tenth
Int worthAround(const Player *owner, Real x, Real y, Real radius)
{
	radius = std::max(radius, 80.0f);
	Real worth = 0.0f;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != owner || (obj->isKindOf(KINDOF_AIRCRAFT) && obj->isSignificantlyAboveTerrain()))
			continue;
		const Real far2 = sqr(x - obj->getPosition()->x) + sqr(y - obj->getPosition()->y);
		if (far2 >= radius * radius)
			continue;
		Real cost = static_cast<Real>(obj->getTemplate()->calcCostToBuild(owner));
		if (obj->isKindOf(KINDOF_COMMANDCENTER))
			cost *= 0.1f;
		if (cost > 3000.0f)
			cost *= 0.1f;
		worth += cost * (1.0f - std::sqrt(far2) / (radius * 2.0f));
	}
	return static_cast<Int>(worth);
}

/** 0x584AF0, 0x815900: where the enemy's buildings stand, the place where a circle of the power's size has the most worth in it:
	* first on a grid of at most 10 x 10, then on one of 11 x 11 a tenth of the radius apart round the best (the middle of those
	* that are equal). The enemy is that of the script's player, or else the first human (0x5572B0) */
void opFirePowerAtMostWorth(const RA3ScriptAction *a)
{
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
	Player *own = resolvePlayer(AsciiString(state().scope.c_str()));
	const Player *enemy = own ? own->getCurrentEnemy() : nullptr;
	for (Int i = 0; i < ThePlayerList->getPlayerCount() && !enemy; ++i)
		if (ThePlayerList->getNthPlayer(i)->getPlayerType() == PLAYER_HUMAN)
			enemy = ThePlayerList->getNthPlayer(i);
	if (!sp || !enemy)
		return;
	const Real radius = std::max(50.0f, sp->getRadiusCursorRadius());
	Real x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
	Bool any = FALSE;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->getControllingPlayer() == enemy && obj->isKindOf(KINDOF_STRUCTURE))
		{
			const Coord3D *at = obj->getPosition();
			x0 = any ? std::min(x0, at->x) : at->x;
			y0 = any ? std::min(y0, at->y) : at->y;
			x1 = any ? std::max(x1, at->x) : at->x;
			y1 = any ? std::max(y1, at->y) : at->y;
			any = TRUE;
		}
	x0 += radius;		// (the original draws in the sides only, not the top and the bottom)
	x1 -= radius;
	if (x0 > x1)
		x0 = x1 = (x0 + x1) * 0.5f;
	const Int nx = std::min(10, static_cast<Int>(std::ceil((x1 - x0) / radius)) + 1);
	const Int ny = std::min(10, static_cast<Int>(std::ceil((y1 - y0) / radius)) + 1);
	Int most = -1;
	Real bestX = x0, bestY = y0;
	for (Int i = 0; i < nx; ++i)
		for (Int j = 0; j < ny; ++j)
		{
			const Real x = i * (x1 - x0) / nx + x0, y = j * (y1 - y0) / ny + y0;
			const Int worth = worthAround(enemy, x, y, radius * 2.0f);
			if (worth > most)
			{
				most = worth;
				bestX = x;
				bestY = y;
			}
		}
	most = -1;
	Int equal = 0;
	Real sumX = 0.0f, sumY = 0.0f;
	for (Int i = -5; i <= 5; ++i)
		for (Int j = -5; j <= 5; ++j)
		{
			const Real x = bestX + i * radius * 0.1f, y = bestY + j * radius * 0.1f;
			const Int worth = worthAround(enemy, x, y, radius);
			if (worth < most)
				continue;
			if (worth > most)
			{
				most = worth;
				equal = 0;
				sumX = sumY = 0.0f;
			}
			++equal;
			sumX += x;
			sumY += y;
		}
	Coord3D at;
	at.x = sumX / equal;
	at.y = sumY / equal;
	at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
	firePowerAt(a, sp, at);
}

/// 0x57ABC0: passengers go with what they are in, except those of the player's own team
void deleteTeam(const RA3ScriptAction *a, Bool onlyLiving)
{
	Team *team = resolveTeam(actStr(a, 0));
	const Bool letOut = team && team->getControllingPlayer() && team->getControllingPlayer()->getDefaultTeam() == team;
	const std::vector<Object *> members = membersOf(team);
	for (Object *m : members)
		if (letOut && m->getContain())
			m->getContain()->removeAllContained(FALSE);
	for (Object *m : members)
		if (!onlyLiving || !m->isEffectivelyDead())
			TheGameLogic->destroyObject(m);
}

void opTeamDelete(const RA3ScriptAction *a)
{
	deleteTeam(a, FALSE);
}

/// 0x5981C0, 0x82C830
void teamIdle(const RA3ScriptAction *a)
{
	const std::vector<Object *> members = commandableMembers(resolveTeam(actStr(a, 0)));
	for (const Object *m : members)
		state().activeTeamAttacks.erase(m->getID());
	if (members.empty())
		return;
	if (TeamOrder group{members})
	{
		if (RA3GroupOrders::stopsOwn())
			RA3GroupOrders::stop(members, CMD_FROM_SCRIPT);
		else
			group->groupIdle(CMD_FROM_SCRIPT);
	}
}

/// 0x583410
void opTeamGuardArea(const RA3ScriptAction *a)
{
	const std::vector<Object *> members = commandableMembers(resolveTeam(actStr(a, 0)));
	const PolygonTrigger *area = resolveTriggerArea(actStr(a, 1));
	if (area && !members.empty())
		if (TeamOrder group{members})
			for (Object *m : members)
				m->getAIUpdateInterface()->aiGuardArea(area, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
}

/// 0x583410, 0x82D200: from the waypoint, if there is one, not from the area's middle
void opTeamGuardAreaFrom(const RA3ScriptAction *a)
{
	const PolygonTrigger *area = resolveTriggerArea(actStr(a, 1));
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
	if (!area)
		return;
	for (Object *m : commandableMembers(resolveTeam(actStr(a, 0))))
	{
		AICommandParms order(AICMD_GUARD_AREA, CMD_FROM_SCRIPT);
		order.m_polygon = area;
		order.m_intValue = GUARDMODE_NORMAL;
		if (wp)
			order.m_coords.push_back(*wp->getLocation());
		m->getAIUpdateInterface()->aiDoCommand(&order);
	}
}

/// 0x5831C0
void opTeamEnter(const RA3ScriptAction *a)
{
	const std::vector<Object *> members = commandableMembers(resolveTeam(actStr(a, 0)));
	Object *target = resolveUnit(actStr(a, 1));
	if (target && !members.empty())
		if (TeamOrder group{members})
			for (Object *m : members)
				m->getAIUpdateInterface()->aiEnter(target, CMD_FROM_SCRIPT);
}

/// 0x58F860, 0x83AC60: a full one is refused at once, and the unit goes on with what it does
void opNamedGarrison(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	Object *target = resolveUnit(actStr(a, 1));
	if (!u || !target || !u->getAIUpdateInterface() || !TheActionManager->canEnterObject(u, target, CMD_FROM_SCRIPT, CHECK_CAPACITY))
		return;
	for (const char *status : { "CARRYING_FLAG", "CLONED" })
		if (RA3WeaponStatuses::isOn(u, status))
			return;
	for (const char *status : { "DEPLOYED", "IN_STASIS", "NOT_IN_WORLD", "UNPACKING" })
		if (RA3WeaponStatuses::isOn(target, status))
			return;
	u->getAIUpdateInterface()->aiEnter(target, CMD_FROM_SCRIPT);
}

/// 0x584610, 0x8344D0, 0x815170: those the building takes, full or not, the nearest first; as if the player had said so
void opTeamGarrison(const RA3ScriptAction *a)
{
	Object *building = resolveUnit(actStr(a, 1));
	const ContainModuleInterface *contain = building ? building->getContain() : nullptr;
	if (!contain)
		return;
	std::vector<std::pair<Real, Object *>> going;
	for (Object *m : commandableMembers(resolveTeam(actStr(a, 0))))
		if (contain->isValidContainerFor(m, FALSE) && !m->isKindOf(KINDOF_IMMOBILE) && !m->isDisabledByType(DISABLED_HELD))
			going.emplace_back(sqr(m->getPosition()->x - building->getPosition()->x) + sqr(m->getPosition()->y - building->getPosition()->y), m);
	std::stable_sort(going.begin(), going.end(), [](const std::pair<Real, Object *> &l, const std::pair<Real, Object *> &r) { return l.first < r.first; });
	for (const std::pair<Real, Object *> &m : going)
		m.second->getAIUpdateInterface()->aiEnter(building, CMD_FROM_PLAYER);
}

/// 0x5846E0, 0x721F70: what has an AI stops for it; what has none puts them out at once
void opExitBuilding(const RA3ScriptAction *a)
{
	Object *building = resolveUnit(actStr(a, 0));
	ContainModuleInterface *contain = building ? building->getContain() : nullptr;
	if (!contain)
		return;
	if (AIUpdateInterface *ai = building->getAIUpdateInterface())
	{
		building->leaveGroup();
		ai->aiIdle(CMD_FROM_SCRIPT);
		contain->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
	}
	else
		contain->removeAllContained(FALSE);
}

/// 0x57A270, 0x82CFC0: those that carry somebody let them out. GGC_RA3_SCRIPT_EXITALL_OLD=1: nothing, as before
void opTeamExitAll(const RA3ScriptAction *a)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCRIPT_EXITALL_OLD");
	if (!RA3GroupOrders::evacuatesOwn() || (old != nullptr && old[0] == '1'))
		return;
	std::vector<ObjectID> ids;
	for (const Object *m : commandableMembers(resolveTeam(actStr(a, 0))))
		ids.push_back(m->getID());
	RA3GroupOrders::evacuate(ids);
}

/// 0x57B580: each gets out of what it is in; its own passengers stay
void opTeamExitBuildings(const RA3ScriptAction *a)
{
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		if (m->getContainedBy() && m->getAIUpdateInterface())
			m->getAIUpdateInterface()->aiExit(nullptr, CMD_FROM_SCRIPT);
}

/// 0x6D5AC0: a part of the health it was made with, down to none
void setHealthPart(Object *obj, Real percent)
{
	if (BodyModuleInterface *body = obj ? obj->getBodyModule() : nullptr)
		body->internalChangeHealth(body->getInitialHealth() * std::max(0.0f, std::min(1.0f, percent * 0.01f)) - body->getHealth());
}

/// 0x57DA00
void opTeamSetHealth(const RA3ScriptAction *a)
{
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		if (!m->isEffectivelyDead())
			setHealthPart(m, actReal(a, 1, 100.0f));
}

/// 0x5927A0: without the unit the counter stays as it is
void opHealthToCounter(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	const BodyModuleInterface *body = u ? u->getBodyModule() : nullptr;
	if (!body)
		return;
	const Real whole = body->getMaxHealth(), left = body->getHealth();
	state().counters[variableKey(actStr(a, 1))].value = left > 0.0f && whole > 0.0f ? std::max(1, static_cast<Int>(left / whole * 100.0f)) : 0;
}

/// 0x579EB0: less than nothing kills
void opDamageTeam(const RA3ScriptAction *a)
{
	std::vector<ObjectID> ids;
	for (const Object *m : membersOf(resolveTeam(actStr(a, 0))))
		if (!m->isEffectivelyDead())
			ids.push_back(m->getID());
	const Real amount = actReal(a, 1, 0.0f);
	for (const ObjectID id : ids)
	{
		Object *m = TheGameLogic->findObjectByID(id);
		if (!m || m->isEffectivelyDead())
			continue;
		if (amount < 0.0f)
		{
			m->kill();
			continue;
		}
		DamageInfo damage;
		damage.in.m_damageType = DAMAGE_UNRESISTABLE;
		damage.in.m_deathType = DEATH_NORMAL;
		damage.in.m_sourceID = INVALID_ID;
		damage.in.m_amount = amount;
		m->attemptDamage(&damage);
	}
}

/// 0x5914A0
void opGiveExperience(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	if (RA3ExperienceTracker *experience = u ? RA3ObjectExtension::experienceTracker(u) : nullptr)
		experience->addExperiencePoints(actInt(a, 1, 0), TRUE);
}

/// 0x54E400: not what is still being built
void sell(Object *building)
{
	if (building && !building->isEffectivelyDead() && !RA3StructureUnpackUpdate::ra3UnderConstruction(building))
		TheBuildAssistant->sellObject(building);
}

void opSellEverything(const RA3ScriptAction *a)
{
	for (const Player *p : playersOf(a, 0))
	{
		std::vector<Object *> buildings;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == p && obj->isKindOf(KINDOF_STRUCTURE))
				buildings.push_back(obj);
		for (Object *building : buildings)
			sell(building);
	}
}

/// 0x583BA0, 0x880E00: its opening counts from now, started before or not
void opStartComputer(const RA3ScriptAction *a)
{
	for (Player *p : playersOf(a, 0))
	{
		state().skirmishAIActivePlayers.insert(p->getPlayerIndex());
		state().aiMakeBasePlayers.insert(p->getPlayerIndex());
		if (RA3AIPlayer *computer = RA3AIPlayer::of(p))
			computer->startSkirmishAI(TRUE);
	}
}

/// 0x58E350: straight to where the object is, however high (all the maps' are at once)
void cameraTo(const Object *obj, const RA3ScriptAction *a, Int first)
{
	if (!obj || !TheTacticalView)
		return;
	TheTacticalView->stopDoingScriptedCamera();
	TheTacticalView->setCameraLock(INVALID_ID);
	TheTacticalView->moveCameraTo(obj->getPosition(), milliseconds(actReal(a, first, 0.0f)), 0, FALSE,
		std::max(0.0f, actReal(a, first + 2, 0.0f)) * 1000.0f, std::max(0.0f, actReal(a, first + 3, 0.0f)) * 1000.0f);
}

/// 0x58E3E0
void opPlayerCameraToNamed(const RA3ScriptAction *a)
{
	for (const Player *p : playersOf(a, 0))
		if (p->isLocalPlayer())
			cameraTo(unitOrRemains(actStr(a, 1)), a, 2);
}

/// 0x555FA0, 0x5C3320: at once is a zoom like any other, and the camera's other movements go on
void opZoomCamera(const RA3ScriptAction *a)
{
	if (TheTacticalView)
		TheTacticalView->zoomCamera(actReal(a, 0, 1.0f), milliseconds(actReal(a, 1, 0.0f)), actReal(a, 2, 0.0f) * 1000.0f, actReal(a, 3, 0.0f) * 1000.0f);
}

/// 0x5D3ED0: with all the camera was doing
void opCameraStopFollow(const RA3ScriptAction *)
{
	if (!TheTacticalView)
		return;
	TheTacticalView->setCameraLock(INVALID_ID);
	TheTacticalView->setCameraLockDrawable(nullptr);
	TheTacticalView->stopDoingScriptedCamera();
}

/// 0x5850F0, 0x559BA0: each he has now of that type, or of that list
void opIgnoreRequirements(const RA3ScriptAction *a)
{
	const RA3SpecialPowerTemplate *power = resolveSpecialPowerTemplate(actStr(a, 0).str());
	if (!power)
		return;
	const std::vector<Player *> owners = playersOf(a, 2);
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (std::find(owners.begin(), owners.end(), obj->getControllingPlayer()) != owners.end() && objectMatchesTypeOrList(obj, actStr(a, 1)))
			if (RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule(obj, power))
				module->setIgnoreRequirements(actBool(a, 3));
}

/// 0x57D110, 0x4D5260: the rank goes up to where the points are, never down; the dying too
void opTeamExperience(const RA3ScriptAction *a)
{
	if (Team *team = resolveTeam(actStr(a, 0)))
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			if (RA3ExperienceTracker *tracker = it.cur() ? RA3ObjectExtension::experienceTracker(it.cur()) : nullptr)
				tracker->setExperienceAndRaiseLevel(actInt(a, 1, 0));
}

/** 0x584740, 0x842020, 0x854639: the buildings of the teams a computer player builds in the old way (teamBuildFromOldBuildSystem,
	* yes where the map says nothing, 0x84B74E); no human's, and no vehicles */
void opExitAllBuildings(const RA3ScriptAction *a)
{
	static const NameKeyType s_oldWay = TheNameKeyGenerator->nameToKey("teamBuildFromOldBuildSystem");
	for (Player *p : playersOf(a, 0))
	{
		if (!RA3AIPlayer::of(p))
			continue;
		for (TeamPrototype *proto : *p->getPlayerTeams())
		{
			TeamsInfo *info = TheSidesList ? TheSidesList->findTeamInfo(proto->getName()) : nullptr;
			Bool exists = FALSE;
			if (info && !info->getDict()->getBool(s_oldWay, &exists) && exists)
				continue;
			for (DLINK_ITERATOR<Team> team = proto->iterate_TeamInstanceList(); !team.done(); team.advance())
				for (DLINK_ITERATOR<Object> it = team.cur()->iterate_TeamMemberList(); !it.done(); it.advance())
					if (it.cur()->isKindOf(KINDOF_STRUCTURE) && it.cur()->getAIUpdateInterface())
						it.cur()->getAIUpdateInterface()->aiEvacuate(FALSE, CMD_FROM_SCRIPT);
		}
	}
}

/// 0x592BC0: of a unit there is
void opRemoveInfoBox(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	if (u && u->getDrawable())
		RA3Tutorial::removeInfoBox(actStr(a, 0).str(), u->getID());
}

/// 0x58D7E0
void opCameraFollow(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	if (!TheTacticalView || !u)
		return;
	TheTacticalView->setCameraLock(u->getID());
	if (actBool(a, 1))
		TheTacticalView->snapToCameraLock();
	TheTacticalView->followAtHeight(actReal(a, 2, 0.0f));
	TheTacticalView->setSnapMode(View::LOCK_FOLLOW, 0.0f);
}

/// 0x5A2B40, 0x5571E0: units, effects and what is drawn; the logic and the scripts go on
void freezeClient(Bool frozen)
{
	state().clientFrozen = frozen;
	TheFramePacer->setClientFrozen(frozen);
}

/// 0x51AD20
void enableHouseColor(const Object *obj, Bool on)
{
	if (!obj)
		return;
	if (on)
		state().noHouseColor.erase(obj->getID());
	else
		state().noHouseColor.insert(obj->getID());
}

/// 0x57DEA0
void opTeamHouseColor(const RA3ScriptAction *a)
{
	if (Team *team = resolveTeam(actStr(a, 0)))
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			enableHouseColor(it.cur(), actBool(a, 1));
}

/// 0x559B30, 0x5C42B0
void opShake(const RA3ScriptAction *a)
{
	const Int strength = actInt(a, 0, 1);
	if (!TheTacticalView || strength < 0 || strength >= View::SHAKE_COUNT)
		return;
	const Coord3D at = TheTacticalView->getPosition();
	TheTacticalView->shake(&at, static_cast<View::CameraShakeType>(strength));
}

/// 0x5069C0: a sound there is
Bool playable(const AsciiString &name)
{
	if (name.isEmpty())
		return FALSE;
	const Bool known = (TheAudio && TheAudio->findAudioEventInfo(name)) || (TheSageAssetManager && (TheSageAssetManager->find("DialogEvent", name.str())
		|| TheSageAssetManager->find("AudioEvent", name.str()) || TheSageAssetManager->find("Multisound", name.str())));
	if (!known)
		trace("no such sound", "", name);
	return known;
}

/// 0x56EC50, 0x508AC0, 0x56EBE0, 0x504670: whoever asks for it (0x518400); what plays of it stops
void opSoundAllowed(const RA3ScriptAction *a, Bool allowed)
{
	const AsciiString &name = actStr(a, 0);
	if (!playable(name))
		return;
	if (allowed)
	{
		state().disabledSoundEvents.erase(toLowerStr(name.str()));
		return;
	}
	state().disabledSoundEvents.insert(toLowerStr(name.str()));
	if (TheAudio)
		TheAudio->dropAudioEvent(name);
}

/// 0x5A2970: a track there is none of leaves everything as it is; the official maps name only such ones (CNC3_SUCCESS, TEMP_RA2_Sco)
void opMusicTrack(const RA3ScriptAction *a, Bool fadeOut, Bool fadeIn)
{
	if (!TheAudio || !playable(actStr(a, 0)))
		return;
	TheAudio->removeAudioEvent(fadeOut ? AHSV_StopTheMusicFade : AHSV_StopTheMusic);
	AudioEventRTS track(actStr(a, 0));
	track.setShouldFade(fadeIn);
	TheAudio->addAudioEvent(&track);
}

/// heard as the player (of that index) does
void play(AudioEventRTS &sound, const AsciiString &name, const Player *as)
{
	notifyAudioPlayed(name);
	if (as)
		sound.setPlayerIndex(as->getPlayerIndex());
	if (TheAudio)
		TheAudio->addAudioEvent(&sound);
}

void opPlaySound(const RA3ScriptAction *a)
{
	if (!playable(actStr(a, 0)))
		return;
	AudioEventRTS sound(actStr(a, 0));
	sound.setIsLogicalAudio(TRUE);
	play(sound, actStr(a, 0), ThePlayerList->getLocalPlayer());
}

void opPlaySoundAt(const RA3ScriptAction *a)
{
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	if (!wp || !playable(actStr(a, 0)))
		return;
	AudioEventRTS sound(actStr(a, 0), wp->getLocation());
	play(sound, actStr(a, 0), ThePlayerList->getLocalPlayer());
}

void opPlaySoundOf(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 1));
	if (!u || !playable(actStr(a, 0)))
		return;
	AudioEventRTS sound(actStr(a, 0), u->getID());
	play(sound, actStr(a, 0), u->getControllingPlayer());
}

/// 0x556800, 0x529CF0: what waits to be said is dropped when it is turned off
void opEvaEnabled(const RA3ScriptAction *a)
{
	if (!TheEva || TheEva->isEvaEnabled() == actBool(a, 0))
		return;
	TheEva->setEvaEnabled(actBool(a, 0));
	if (!actBool(a, 0) && RA3Eva::get())
		RA3Eva::get()->dropWaiting();
}

/// 0x56E9D0, 0x916420: the music the game chooses itself stands back until a script lets it go on
void opPathMusic(const RA3ScriptAction *a)
{
	if (actStr(a, 0).isEmpty())
		return;
	RA3AudioSettings4::suspendDynamicMusic();
	if (!RA3AudioSettings4::triggerPathMusicEvent(actStr(a, 0).str()))
		RA3Music::event(actStr(a, 0).str());
}

/// 0x58F3E0: once for each second, half a second apart (0x53A730), in the owner's colour if it is not said
void flash(const Object *obj, Int seconds, const Color *color)
{
	if (obj && obj->getDrawable() && seconds > 0)
		state().scriptFlashes[obj->getID()] = MapScriptState::Flash{ seconds, color ? *color : obj->getIndicatorColor() };
}

/// 0x57B020
void flashTeam(const RA3ScriptAction *a, const Color *color)
{
	const std::vector<Object *> members = membersOf(resolveTeam(actStr(a, 0)));
	if (std::any_of(members.begin(), members.end(), [](const Object *m) { return isThing(m) != FALSE; }))
		for (const Object *m : members)
		{
			if (!m->getDrawable())
				return;
			flash(m, actInt(a, 1, 0), color);
		}
}

void opTeamFlash(const RA3ScriptAction *a)
{
	flashTeam(a, nullptr);
}

/// 0x597CA0: flashes twice, then keeps its outline until another is set; a word there is not changes none
void opNamedOutline(const RA3ScriptAction *a)
{
	static const struct { const char *word; unsigned mark; } s_marks[] = { { "NONE", 0u }, { "SELECTED", 0x40u }, { "HOVER_SELECT", 0x80u }, { "HOVER_ATTACK", 0xC0u } };
	const Object *u = unitOrRemains(actStr(a, 0));
	if (!u)
		return;
	for (const auto &m : s_marks)
		if (actStr(a, 1).compareNoCase(m.word) == 0)
		{
			if (m.mark == 0)
			{
				state().scriptOutlines.erase(u->getID());
				return;
			}
			state().scriptOutlines[u->getID()] = m.mark;
		}
	flash(u, 2, nullptr);
}

/// 0x57B890, 0x57B790 (0xAAD150, 0xAAD1E0)
void showCounter(const RA3ScriptAction *a, Bool timer)
{
	const char *name = actStr(a, 0).str(), *label = actStr(a, 1).str();
	if (timer)
		RA3Tutorial::showCountdownTimer(name, label);
	else
		RA3Tutorial::showCounter(name, label);
	RA3Tutorial::showCounterRow(name, label, timer ? timerKey(actStr(a, 0)) : variableKey(actStr(a, 0)), timer != FALSE);
}

/// 0x57B910, 0xAA89E0: both are kept under their names in one table
void opHideCounter(const RA3ScriptAction *a)
{
	RA3Tutorial::hideCountdownTimer(actStr(a, 0).str());
	RA3Tutorial::hideCounter(actStr(a, 0).str());
	RA3Tutorial::hideCounterRow(actStr(a, 0).str());
}

/// 0x576BD0, 0xB188F0: the original's kinds of event; there are none above 7
void radarEvent(const Coord3D &at, Int kind)
{
	if (!TheRadar || kind < 0 || kind > 7)
		return;
	const RadarEventType type = kind == 6 ? RADAR_EVENT_BEACON_PULSE : kind == 5 ? RADAR_EVENT_INFORMATION : mapRA3RadarEventType(kind);
	TheRadar->createEvent(&at, type);
}

void opRadarEvent(const RA3ScriptAction *a)
{
	if (a->getNumParameters() < 1 || !a->getParameter(0))
		return;
	Coord3D at = {0.0f, 0.0f, 0.0f};
	a->getParameter(0)->getCoord3D(&at);
	radarEvent(at, actInt(a, 1, 0));
}

void opObjectRadarEvent(const RA3ScriptAction *a)
{
	if (const Object *u = unitOrRemains(actStr(a, 0)))
		radarEvent(*u->getPosition(), actInt(a, 1, 0));
}

/// 0x592B30: of a unit there is
void opShowInfoBox(const RA3ScriptAction *a)
{
	if (const Object *u = resolveUnit(actStr(a, 0)))
		RA3Tutorial::showInfoBox(actStr(a, 0).str(), u->getID(), u->getPosition(), actStr(a, 1).str(), actReal(a, 2, 0.0f), actStr(a, 3).str());
}

/// 0x84F0C0: the living ones on the map that one can select
std::vector<Object *> shownMembers(const std::vector<Object *> &members)
{
	std::vector<Object *> shown;
	for (Object *m : members)
		if (!m->isEffectivelyDead() && !m->getContainedBy() && !RA3WeaponStatuses::isOn(m, "UNSELECTABLE") && m->isKindOf(KINDOF_SELECTABLE))
			shown.push_back(m);
	return shown;
}

/// 0x584BC0: at the middle of the team, not at one of it
void opFirePowerOnTeam(const RA3ScriptAction *a)
{
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
	const std::vector<Object *> members = membersOf(resolveTeam(actStr(a, 2)));
	if (sp && std::any_of(members.begin(), members.end(), [](const Object *m) { return isThing(m) != FALSE; }))
		firePowerAt(a, sp, middleOf(shownMembers(members)));
}

/// 0x57BD10, 0x56EB00: the conditions USER_1 .. USER_10 by their number
void opTeamUserCondition(const RA3ScriptAction *a)
{
	const Int number = actInt(a, 1, 1);
	char name[16];
	snprintf(name, sizeof(name), "USER_%d", number >= 1 && number <= 10 ? number : 1);
	const int bit = ModelConditionFlags::getSingleBitFromName(name);
	if (bit < 0)
		return;
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		if (actBool(a, 2))
			m->setModelConditionState(static_cast<ModelConditionFlagType>(bit));
		else
			m->clearModelConditionState(static_cast<ModelConditionFlagType>(bit));
}

/// 0x584D80: from where its first member is
void opTeamAttackMoveTowards(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const std::vector<Object *> all = membersOf(team), members = commandableMembers(team);
	const Object *target = all.empty() ? nullptr : nearestOfType(*all.front()->getPosition(), actStr(a, 1));
	if (target && RA3GroupOrders::teamsOwn())
	{
		// (571F60, command 69, 76EE90: an attack move to where it stands now, state 33; every member with an AI, whether it can attack or not)
		for (Object *m : all)
			if (AIUpdateInterface *ai = m->getAIUpdateInterface())
				ai->aiAttackMoveToPosition(target->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
	}
	else if (target && !members.empty())
		if (TeamOrder group{members})
			group->groupAttackMoveToPosition(target->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// 0x592370
void opSelect(const RA3ScriptAction *a)
{
	const ScriptSelects free(state().selectionLocked);
	Object *u = unitOrRemains(actStr(a, 1));
	if (!u)
		return;
	for (Player *p : playersOf(a, 0))
	{
		if (p->isLocalPlayer() && TheInGameUI)
		{
			TheInGameUI->deselectAllDrawables();
			if (Drawable *d = u->getDrawable())
				TheInGameUI->selectDrawable(d);
		}
		if (RA3GroupOrders::withoutGroups() && RA3Player::of(p))
			RA3Player::of(p)->selectOnly(u);
		else if (AIGroupPtr group = TheAI->createGroup())
		{
			group->add(u);
#if RETAIL_COMPATIBLE_AIGROUP
			p->setCurrentlySelectedAIGroup(group);
			TheAI->destroyGroup(group);
#else
			p->setCurrentlySelectedAIGroup(group.Peek());
#endif
		}
	}
}

/// 0x57B200, 0x83CE30, 0x84F0C0: only for a team with something other than buildings; in the middle of those one can select
void opTeamRadarEvent(const RA3ScriptAction *a)
{
	const std::vector<Object *> members = membersOf(resolveTeam(actStr(a, 0)));
	if (!TheRadar || std::none_of(members.begin(), members.end(), [](const Object *m) {
			return !m->isEffectivelyDead() && !m->isDestroyed() && !m->isKindOf(KINDOF_STRUCTURE) && !m->isKindOf(KINDOF_PROJECTILE)
				&& !objectMatchesKindOfName(m, "IGNORE_FOR_VICTORY"); }))
		return;
	radarEvent(middleOf(shownMembers(members)), actInt(a, 1, 0));
}

/// 0x584390: for every human if there is no such player
void opRevealAll(const RA3ScriptAction *a)
{
	std::vector<Player *> players = playersOf(a, 0);
	if (players.empty())
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (ThePlayerList->getNthPlayer(i)->getPlayerType() == PLAYER_HUMAN)
				players.push_back(ThePlayerList->getNthPlayer(i));
	for (const Player *p : players)
		ThePartitionManager->revealMapForPlayer(p->getPlayerIndex());
}

// ---- those only Uprising's maps use (its table has them under the same numbers)

/// 0x598480, 0x58A9C0, 0x595280: the name stands for the unit from now on; one without a name of its own is known by it
void opSetUnitReference(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 1));
	const AsciiString &name = actStr(a, 0);
	if (!u || name.isEmpty())
		return;
	state().unitRefs[normalizeScriptKey(name)] = u->getID();
	if (u->getName().isEmpty())
	{
		const char *slash = strchr(name.str(), '/');
		state().namesSeen.insert(toLowerStr(slash && slash[1] ? slash + 1 : name.str()));
	}
}

/// 0x59A8E0: so many times, 0 for good
void opUnitSequenceLooping(const RA3ScriptAction *a)
{
	const Object *u = resolveUnit(actStr(a, 0));
	const FoundScript found = findScoped(actStr(a, 1));
	if (!sequenceOn() || !u || !found.script)
		return;
	SequentialScript run;
	run.script = found.script;
	run.owner = found.owner;
	run.objectID = u->getID();
	run.timesToLoop = actInt(a, 2, 0) - 1;
	appendSequence(run);
}

/// 0x5921C0, 0x559DF0: the dead and those being built only if it says so
void opKindToCounter(const RA3ScriptAction *a)
{
	Int n = 0;
	forEachInSet(playersOf(a, 0), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
	{
		if (objectMatchesKindOfName(obj, actStr(a, 1)) && (actBool(a, 3) || (!obj->isEffectivelyDead() && !obj->isDestroyed()))
			&& (actBool(a, 4) || !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)))
			++n;
	});
	state().counters[variableKey(actStr(a, 2))].value = n;
}

/// 0x58F960: the nearest garrison building that no one, or his own player, has gone into; full or not
void opNamedGarrisonNearest(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	if (!u || !u->getAIUpdateInterface() || !u->getControllingPlayer())
		return;
	Object *best = nullptr;
	Real nearest = 0.0f;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const ContainModuleInterface *contain = obj != u && obj->isKindOf(KINDOF_STRUCTURE) && !obj->isDestroyed() ? obj->getContain() : nullptr;
		if (!contain || !contain->isGarrisonable() || !objectMatchesKindOfName(obj, "GARRISON"))
			continue;
		const PlayerMaskType who = contain->getPlayerWhoEntered();
		if (who != 0 && who != u->getControllingPlayer()->getPlayerMask())
			continue;
		const Real distance = sqr(obj->getPosition()->x - u->getPosition()->x) + sqr(obj->getPosition()->y - u->getPosition()->y);
		if (!best || distance < nearest)
		{
			best = obj;
			nearest = distance;
		}
	}
	if (best)
		u->getAIUpdateInterface()->aiEnter(best, CMD_FROM_SCRIPT);
}

/// of each player's nearest one the nearest to the team (3D), and the team goes there
void moveTeamToNearest(const RA3ScriptAction *a, const std::function<const Object *(const Coord3D &, const Player *)> &nearestOf)
{
	Team *team = resolveTeam(actStr(a, 0));
	if (!team)
		return;
	const Coord3D from = middleOf(shownMembers(membersOf(team)));
	const Object *best = nullptr;
	Real nearest = 0.0f;
	for (const Player *p : playersOf(a, 2))
		if (const Object *obj = nearestOf(from, p))
		{
			Coord3D d = *obj->getPosition();
			d.sub(from);
			if (!best || d.length() < nearest)
			{
				best = obj;
				nearest = d.length();
			}
		}
	const std::vector<Object *> members = commandableMembers(team);
	if (best && !members.empty())
		if (TeamOrder group{members})
		{
			if (RA3GroupOrders::teamsOwn())
				RA3GroupOrders::send(members, *best->getPosition(), FALSE, CMD_FROM_SCRIPT);
			else
				group->groupMoveToPosition(best->getPosition(), FALSE, CMD_FROM_SCRIPT);
		}
}

/// 0x585270, 0x83E8C0
void opTeamMoveToNearestKind(const RA3ScriptAction *a)
{
	moveTeamToNearest(a, [a](const Coord3D &from, const Player *p)
	{
		const Object *best = nullptr;
		Real nearest = 0.0f;
		forEachInSet({ const_cast<Player *>(p) }, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
		{
			const Real distance = sqr(obj->getPosition()->x - from.x) + sqr(obj->getPosition()->y - from.y);
			if (objectMatchesKindOfName(obj, actStr(a, 1)) && (!best || distance < nearest))
			{
				best = obj;
				nearest = distance;
			}
		});
		return best;
	});
}

/// 0x585430
void opTeamMoveToNearestOwned(const RA3ScriptAction *a)
{
	moveTeamToNearest(a, [a](const Coord3D &from, const Player *p) -> const Object * { return nearestOfType(from, actStr(a, 1), p); });
}

/// 0x58E800: as many of the others as fit, by the engine's own packing (PartitionSolver, the fast one)
void opTeamLoadTransports(const RA3ScriptAction *a)
{
	EntriesVec units;
	SpacesVec transports;
	Team *team = resolveTeam(actStr(a, 0));
	if (!team)
		return;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		const Object *m = it.cur();
		if (!m)
			continue;
		if (!m->isKindOf(KINDOF_TRANSPORT))
			units.push_back(std::make_pair(m->getID(), static_cast<UnsignedInt>(m->getTransportSlotCount())));
		else if (m->getContain())
			transports.push_back(std::make_pair(m->getID(), static_cast<UnsignedInt>(m->getContain()->getContainMax())));
	}
	PartitionSolver packing(units, transports, PREFER_FAST_SOLUTION);
	packing.solve();
	for (const auto &pair : packing.getSolution())
	{
		Object *unit = TheGameLogic->findObjectByID(pair.first), *transport = TheGameLogic->findObjectByID(pair.second);
		if (unit && transport && unit->getAIUpdateInterface())
			unit->getAIUpdateInterface()->aiEnter(transport, CMD_FROM_SCRIPT);
	}
}

/// 0x58EFE0
void opUnitGuardObject(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0)), *target = resolveUnit(actStr(a, 1));
	if (u && target && u->getAIUpdateInterface())
		u->getAIUpdateInterface()->aiGuardObject(target, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
}

/// 0x58F030: from the waypoint if there is one
void opUnitGuardAreaFrom(const RA3ScriptAction *a)
{
	const Object *u = resolveUnit(actStr(a, 0));
	const PolygonTrigger *area = resolveTriggerArea(actStr(a, 1));
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
	if (!u || !u->getAIUpdateInterface() || !area)
		return;
	AICommandParms order(AICMD_GUARD_AREA, CMD_FROM_SCRIPT);
	order.m_polygon = area;
	order.m_intValue = GUARDMODE_NORMAL;
	if (wp)
		order.m_coords.push_back(*wp->getLocation());
	const_cast<AIUpdateInterface *>(u->getAIUpdateInterface())->aiDoCommand(&order);
}

/// 0x591210, 0x76EE90: to where the nearest of that type is now (no object list; the map gives no owner)
void opUnitAttackMoveTowards(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	if (!u || !u->getAIUpdateInterface() || isObjectListName(actStr(a, 1)))
		return;
	if (const Object *target = nearestOfType(*u->getPosition(), actStr(a, 1)))
	{
		const Coord3D to = *target->getPosition();
		u->getAIUpdateInterface()->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
	}
}

/// 0x804A00: the middle of those that can be picked and are not held; if there are none, of all that are not held
Coord3D middleOfGroup(const std::vector<Object *> &members)
{
	Coord3D middle;
	for (const Bool picked : { TRUE, FALSE })
	{
		Int n = 0;
		middle.zero();
		for (const Object *m : members)
			if (!m->isDisabledByType(DISABLED_HELD) && (!picked || m->isSelectable()))
			{
				middle.add(*m->getPosition());
				++n;
			}
		if (n > 0)
		{
			middle.scale(1.0f / static_cast<Real>(n));
			break;
		}
	}
	return middle;
}

/** 0x57C080: the first of the team with the command's power (or, without one, with a command of that type) must be able to use it;
	* then all use it on the enemy nearest to them that may be shot at (6FE160: he sees us as an enemy). A command that asks for a
	* place (option 8) is given his; one that asks for a target (options 0 to 2) only if it is one for it (4D8D60) */
void opTeamCommandOnNearestEnemy(const RA3ScriptAction *a)
{
	const std::vector<Object *> members = commandableMembers(resolveTeam(actStr(a, 0)));
	RA3UIData::Command command;
	if (members.empty() || !RA3UIData::command(actStr(a, 1).str(), command))
		return;
	const RA3SpecialPowerTemplate *sp = command.power.empty() ? nullptr : resolveSpecialPowerTemplate(command.power.c_str());
	const RA3UpgradeTemplate *upgrade = command.upgrade.empty() ? nullptr : resolveUpgradeTemplate(command.upgrade.c_str());
	const Object *user = nullptr;
	for (const Object *m : members)
	{
		Bool has = sp && RA3ObjectExtension::specialPowerModule(m, sp);
		const RA3LogicCommandSet *set = !sp && TheRA3LogicCommandSetStore ? TheRA3LogicCommandSetStore->findForObject(m) : nullptr;
		if (set)
			for (const RA3LogicCommand *own : set->getCommands())	// (0x805530)
			{
				RA3UIData::Command it;
				has = has || (own && RA3UIData::command(own->getRawName().str(), it) && it.type == command.type);
			}
		if (has)
		{
			user = m;
			break;
		}
	}
	if (!user || (sp && !canUsePowerNow(user, sp))
		|| (!sp && upgrade && (!RA3ObjectExtension::affectedByUpgrade(user, upgrade) || RA3ObjectExtension::hasUpgrade(user, upgrade))))
		return;
	const Coord3D from = middleOfGroup(members);
	const Bool atPlace = (command.options & 0x100) != 0;
	Object *best = nullptr;
	Real nearest = 0.0f;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj == user || obj->getContainedBy() || obj->isDestroyed() || obj->getRelationship(user) != ENEMIES || obj->isKindOf(KINDOF_INERT)
			|| obj->isKindOf(KINDOF_UNATTACKABLE) || objectMatchesKindOfName(obj, "NOT_AUTOACQUIRABLE"))
			continue;
		if (!atPlace && (command.options & 7) != 0 && sp && !RA3SpecialPowerModule::ra3TargetValid(user, sp, nullptr, obj, nullptr))
			continue;
		const Real distance = sqr(obj->getPosition()->x - from.x) + sqr(obj->getPosition()->y - from.y);
		if (!best || distance < nearest)
		{
			best = obj;
			nearest = distance;
		}
	}
	if (!best)
		return;
	const Coord3D place = *best->getPosition();
	for (Object *m : members)
		runUnitCommand(m, actStr(a, 1), atPlace ? nullptr : best, atPlace ? &place : nullptr);
}

/// 0x57ABF0: each from the place on the path nearest to him
void opTeamWander(const RA3ScriptAction *a)
{
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
	{
		AIUpdateInterface *ai = m->getAIUpdateInterface();
		if (!ai)
			continue;
		const Waypoint *start = TheTerrainLogic->getClosestWaypointOnPath(m->getPosition(), actStr(a, 1));
		if (!start)
			return;
		ai->chooseLocomotorSet(LOCOMOTORSET_WANDER);
		ai->aiWander(start, CMD_FROM_SCRIPT);
	}
}

/// 0x722700, 0x722730: asleep a unit does nothing and takes no orders, whoever gives them
void setAsleep(Object *obj, Bool asleep)
{
	if (RA3AIUpdateInterface *ai = obj ? RA3AIUpdateInterface::of(obj) : nullptr)
		ai->ra3SetAsleep(asleep);
}

/// 0x57A1F0
void opTeamSleep(const RA3ScriptAction *a)
{
	if (Team *team = resolveTeam(actStr(a, 0)))
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			setAsleep(it.cur(), actBool(a, 1));
}

/// 0x57BED0
void opTeamClearModelCondition(const RA3ScriptAction *a)
{
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		applyModelConditionToObject(m, actStr(a, 1), 0.0f, FALSE);
}

/// 0x5924E0, 0x7437E0: nothing for one at the top
void opUnitGainLevel(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	RA3ExperienceTracker *tracker = u ? RA3ObjectExtension::experienceTracker(u) : nullptr;
	if (tracker && tracker->canGainExpForLevel(1))
		tracker->setMinVeterancyLevel(static_cast<VeterancyLevel>(tracker->getCurrentRank()), actBool(a, 1));
}

/// 0x5914E0
void opUnitExperience(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	if (RA3ExperienceTracker *tracker = u ? RA3ObjectExtension::experienceTracker(u) : nullptr)
		tracker->setExperienceAndRaiseLevel(actInt(a, 1, 0));
}

/// 0x591520: the highest rank its own experience takes it to
void opUnitMaxLevel(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	if (RA3ExperienceTracker *tracker = u ? RA3ObjectExtension::experienceTracker(u) : nullptr)
		tracker->setMaxRank(actInt(a, 1, 0));
}

/// 0x590C20: as CAMERA_FOLLOW_NAMED, but it only comes after the unit once that is so far away
void opCameraTether(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	if (!TheTacticalView || !u)
		return;
	TheTacticalView->setCameraLock(u->getID());
	if (actBool(a, 1))
		TheTacticalView->snapToCameraLock();
	TheTacticalView->setSnapMode(View::LOCK_TETHER, actReal(a, 2, 0.0f));
}

/// 0x597570: where the first of the team is
void opPlaySoundAtTeam(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 1));
	const Object *first = nullptr;
	if (team)
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done() && !first; it.advance())
			first = it.cur();
	if (!first || !playable(actStr(a, 0)))
		return;
	AudioEventRTS sound(actStr(a, 0), first->getID());
	play(sound, actStr(a, 0), first->getControllingPlayer());
}

/// 0x555EE0, 0x4FFB40: from one level to the other, how long to get there, to stay, and to come back (seconds)
void opFadeVolume(const RA3ScriptAction *a)
{
	MapScriptState::VolumeFade &fade = state().volumeFade;
	fade.from = fade.level = std::max(0.0f, std::min(1.0f, actReal(a, 0, 1.0f)));
	fade.to = std::max(0.0f, std::min(1.0f, actReal(a, 1, 1.0f)));
	fade.in = actReal(a, 2, 0.0f);
	fade.hold = actReal(a, 3, 0.0f);
	fade.out = actReal(a, 4, 0.0f);
	fade.at = 0.0f;
	fade.running = TRUE;
	if (TheAudio)
		TheAudio->refreshVolumes();
}

/// 0x555F30, 0x508AA0
void opSoundImmuneToFade(const RA3ScriptAction *a)
{
	state().soundsNotFaded.insert(toLowerStr(actStr(a, 0).str()));
	if (TheAudio)
		TheAudio->refreshVolumes();
}

typedef void (*CheckedAction)(const RA3ScriptAction *a);

const std::unordered_map<std::string, CheckedAction> &checkedActions()
{
	static const std::unordered_map<std::string, CheckedAction> s_actions = {
		{ "ALLOW_DISALLOW_ONE_BUILDING", opAllowDisallowOneBuilding },
		{ "TECHTREE_MODIFY_BUILDABILITY_OBJECT", opTechtreeModifyBuildability },
		{ "PLAYER_DISABLE_BASE_CONSTRUCTION", [](const RA3ScriptAction *a) { opSetCanBuildBase(a, FALSE); } },
		{ "PLAYER_ENABLE_BASE_CONSTRUCTION", [](const RA3ScriptAction *a) { opSetCanBuildBase(a, TRUE); } },
		{ "PLAYER_DISABLE_UNIT_CONSTRUCTION", [](const RA3ScriptAction *a) { opSetCanBuildUnits(a, FALSE); } },
		{ "PLAYER_ENABLE_UNIT_CONSTRUCTION", [](const RA3ScriptAction *a) { opSetCanBuildUnits(a, TRUE); } },
		{ "PLAYER_DISABLE_FACTORIES", [](const RA3ScriptAction *a) { opSetFactoriesEnabled(a, FALSE); } },
		{ "PLAYER_ENABLE_FACTORIES", [](const RA3ScriptAction *a) { opSetFactoriesEnabled(a, TRUE); } },
		{ "PLAYER_SET_MONEY_CAP", opSetMoneyCap },
		{ "PLAYER_SET_MONEY", opSetMoney },
		{ "PLAYER_GIVE_MONEY", opGiveMoney },
		{ "PLAYER_SET_MAX_PLAYER_POWER_POINTS", opSetMaxPowerPoints },
		{ "PLAYER_SET_PLAYER_POWER_POINTS", opSetPowerPoints },
		{ "PLAYER_GRANT_SPECIAL_POWER", opGrantSpecialPower },
		{ "PLAYER_FIRE_SPECIAL_POWER_AT_WAYPOINT", opPlayerFirePowerAtWaypoint },
		{ "NAMED_FIRE_SPECIAL_POWER_AT_WAYPOINT", opNamedFirePowerAtWaypoint },
		{ "UNIT_SET_MODELCONDITION", opSetUserModelCondition },
		{ "NAMED_SET_DISABLED", opSetDisabled },
		{ "PLAYER_SET_ALL_UNITS_TO_FLEE", opUnitsFlee },
		{ "PLAYER_SET_OVERRIDE_RELATION_TO_TEAM", opOverrideRelationToTeam },
		{ "UNIT_SET_STANCE", opSetStance },
		{ "NAMED_SET_MAX_HEALTH", opSetMaxHealth },
		{ "NAMED_CUSTOM_COLOR", opCustomColor },
		{ "NAMED_FACE_WAYPOINT", opFaceWaypoint },
		{ "NAMED_FACE_NAMED", opFaceNamed },
		{ "NAMED_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT", opFollowWaypointsStartingAt },
		{ "TEAM_FOLLOW_WAYPOINTS", opTeamFollowWaypoints },
		{ "TEAM_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT", opTeamFollowWaypointsStartingAt },
		{ "TEAM_FOLLOW_WAYPOINTS_EXACT", opTeamFollowWaypointsExact },
		{ "TEAM_ATTACK_MOVE_FOLLOW_WAYPOINTS", opTeamAttackMoveFollowWaypoints },
		{ "NAMED_ATTACK_FOLLOW_WAYPOINTS", opNamedAttackFollowWaypoints },
		{ "MOVE_TEAM_TO", opMoveTeamTo },
		{ "MOVE_TEAM_HOME", opMoveTeamHome },
		{ "TEAM_ATTACK_TEAM", opTeamAttackTeam },
		{ "NAMED_ATTACK_TEAM", opNamedAttackTeam },
		{ "TEAM_ATTACK_NAMED", opTeamAttackNamed },
		{ "UNIT_CONTEXT_SENSITIVE_ATTACK", [](const RA3ScriptAction *a) { enterIfAble(resolveUnit(actStr(a, 0)), resolveUnit(actStr(a, 1))); } },
		{ "TEAM_CONTEXT_SENSITIVE_ATTACK", [](const RA3ScriptAction *a) {
			Object *target = resolveUnit(actStr(a, 1));
			for (Object *m : commandableMembers(resolveTeam(actStr(a, 0))))
				enterIfAble(m, target);
		} },
		{ "TEAM_GUARD_OBJECT", opNothing },
		{ "NAMED_USE_COMMANDBUTTON_ABILITY", opNamedCommand },
		{ "NAMED_USE_COMMANDBUTTON_ABILITY_AT_WAYPOINT", opNamedCommandAtWaypoint },
		{ "NAMED_USE_COMMANDBUTTON_ABILITY_ON_NAMED", opNamedCommandOnNamed },
		{ "TEAM_USE_COMMANDBUTTON_ABILITY", opTeamCommand },
		{ "TEAM_USE_COMMANDBUTTON_ABILITY_AT_WAYPOINT", opTeamCommandAtWaypoint },
		{ "NAMED_GARRISON_SPECIFIC_BUILDING_INSTANTLY", opNamedGarrisonInstantly },
		{ "TEAM_GARRISON_SPECIFIC_BUILDING_INSTANTLY", opTeamGarrisonInstantly },
		{ "TEAM_GARRISON_TEAM_INSTANTLY", opTeamGarrisonTeamInstantly },
		{ "PLAYER_SET_SPECIAL_POWER_COUNTDOWN", opPlayerPowerCountdown },
		{ "GIVE_PLAYER_UPGRADE", opGivePlayerUpgrade },
		{ "TEAM_KILL", opTeamKill },
		{ "TEAM_MERGE_INTO_TEAM", opTeamMerge },
		{ "TEAM_REMOVE_ALL_OVERRIDE_RELATIONS", opTeamRemoveOverrides },
		{ "SET_PLAYER_OWNERSHIP_OF_TYPE_COUNTER", opOwnershipToCounter },
		{ "SET_REF_TO_NEREST_TEAM_OF_TYPE_OWNED_BY_PLAYER", [](const RA3ScriptAction *a) { setNearestReference(a, FALSE); } },
		{ "SET_REF_TO_NEREST_TEAM_OF_UNNAMED_TYPE_OWNED_BY_PLAYER", [](const RA3ScriptAction *a) { setNearestReference(a, TRUE); } },
		{ "MAP_REVEAL_AT_WAYPOINT", opRevealAtWaypoint },
		{ "MAP_REVEAL_PERMANENTLY_AT_WAYPOINT", opRevealPermanently },
		{ "MAP_REVEAL_PERMANENTLY_IN_TRIGGER", opRevealAreaPermanently },
		{ "MAP_SHROUD_SET_RESHROUD_TIME", opReshroudTime },
		{ "DEFEAT", opDefeat },
		{ "FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE_BY_PLAYER", opFirePowerOnNearest },
		{ "SKIRMISH_FIRE_SPECIAL_POWER_AT_MOST_COST", opFirePowerAtMostWorth },
		{ "NAMED_DELETE", opNamedDelete },
		{ "TEAM_DELETE", opTeamDelete },
		{ "TEAM_STOP", teamIdle },
		{ "TEAM_GUARD_AREA", opTeamGuardArea },
		{ "TEAM_GUARD_AREA_FROM_POSITION", opTeamGuardAreaFrom },
		{ "TEAM_ENTER_NAMED", opTeamEnter },
		{ "NAMED_GARRISON_SPECIFIC_BUILDING", opNamedGarrison },
		{ "TEAM_GARRISON_SPECIFIC_BUILDING", opTeamGarrison },
		{ "EXIT_SPECIFIC_BUILDING", opExitBuilding },
		{ "TEAM_EXIT_ALL", opTeamExitAll },
		{ "TEAM_EXIT_ALL_BUILDINGS", opTeamExitBuildings },
		{ "UNIT_SET_HEALTH", [](const RA3ScriptAction *a) { setHealthPart(resolveUnit(actStr(a, 0)), actReal(a, 1, 100.0f)); } },		// 0x585AE0
		{ "TEAM_SET_HEALTH", opTeamSetHealth },
		{ "SET_UNIT_HEALTH_PERCENTAGE_TO_COUNTER", opHealthToCounter },
		{ "DAMAGE_MEMBERS_OF_TEAM", opDamageTeam },
		{ "UNIT_GIVE_EXPERIENCE_POINTS", opGiveExperience },
		{ "TEAM_SET_STANCE", [](const RA3ScriptAction *a) {		// 0x57E040
			for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
				if (RA3StancesBehavior::of(m))
					setStanceOnObject(m, actInt(a, 1, 0)); } },
		{ "SELL_OBJECT", [](const RA3ScriptAction *a) { sell(resolveUnit(actStr(a, 0))); } },
		{ "PLAYER_SELL_EVERYTHING", opSellEverything },
		{ "SKIRMISH_AI_START", opStartComputer },
		{ "PLAYER_AI_CHANGE_ECONOMY_MANAGER", opNothing },		// 0x583A20: the original's asks for a manager there is not (0x87F888)
		{ "PLAYER_AI_CHANGETEAMBUILDER", opNothing },
		{ "TEAM_CREATE_RADAR_EVENT", opTeamRadarEvent },
		{ "RADAR_CREATE_EVENT", opRadarEvent },
		{ "OBJECT_CREATE_RADAR_EVENT", opObjectRadarEvent },
		{ "NAMED_SHOW_INFOBOX", opShowInfoBox },
		{ "FIRE_SPECIAL_POWER_ON_TEAM", opFirePowerOnTeam },
		{ "TEAM_SET_MODELCONDITION", opTeamUserCondition },
		{ "TEAM_ATTACK_MOVE_TOWARDS_NEAREST_OBJECT_TYPE", opTeamAttackMoveTowards },
		{ "SELECT_OBJECT", opSelect },
		{ "MAP_REVEAL_ALL", opRevealAll },
		{ "CAMPAIGN_CREATE_AUTO_SAVE", opAutoSave },
		{ "TEAM_PARTIAL_USE_COMMANDBUTTON", opTeamPartCommand },
		{ "UNIT_SPAWN_NAMED_OBJECT_ON_TEAM_AT_NAMED_OBJECT_LOCATION", opSpawnAtNamed },
		{ "MOVE_CAMERA_TO_NAMED", [](const RA3ScriptAction *a) { cameraTo(unitOrRemains(actStr(a, 0)), a, 1); } },
		{ "PLAYER_CAMERA_MOVE_TO_NAMED", opPlayerCameraToNamed },
		{ "ZOOM_CAMERA", opZoomCamera },
		{ "CAMERA_STOP_FOLLOW", opCameraStopFollow },
		{ "CAMERA_STOP_TETHER_NAMED", opCameraStopFollow },
		{ "SCREEN_SHAKE", opShake },
		{ "CAMERA_FOLLOW_NAMED", opCameraFollow },
		{ "PLAYER_UNIT_TYPE_SPECIAL_POWER_IGNORE_REQUIREMENTS", opIgnoreRequirements },
		{ "TEAM_SET_EXPERIENCE_POINTS", opTeamExperience },
		{ "PLAYER_EXIT_ALL_BUILDINGS", opExitAllBuildings },
		{ "NAMED_REMOVE_INFOBOX", opRemoveInfoBox },
		{ "FREEZE_TIME", [](const RA3ScriptAction *) { freezeClient(TRUE); } },
		{ "UNFREEZE_TIME", [](const RA3ScriptAction *) { freezeClient(FALSE); } },
		{ "SET_CAMERA_CLIP_DEPTH_MULTIPLIER", [](const RA3ScriptAction *a) {
			if (TheTacticalView) TheTacticalView->setFarClipScale(actReal(a, 0, 1.0f)); } },
		{ "CAMERA_BLOOM_EFFECT_BEGIN", opNothing },		// 0x5569C0: a flag that is on from the start (0x6C97A0) and that nothing reads
		{ "DISABLE_BORDER_SHROUD", [](const RA3ScriptAction *) {		// 0x556560
			TheDisplay->setBorderShroudLevel(static_cast<CellShroudStatus>(TheGlobalData->m_clearAlpha)); } },
		{ "SHOW_MILITARY_CAPTION", [](const RA3ScriptAction *a) {		// 0x5777C0, 0xAC4CB0
			RA3Tutorial::showMilitaryCaption(actStr(a, 0).str(), actReal(a, 1, 0.0f)); } },
		{ "UNIT_ENABLE_HOUSE_COLOR", [](const RA3ScriptAction *a) { enableHouseColor(unitOrRemains(actStr(a, 0)), actBool(a, 1)); } },
		{ "TEAM_ENABLE_HOUSE_COLOR", opTeamHouseColor },
		{ "PLAY_SOUND_EFFECT", opPlaySound },
		{ "PLAY_SOUND_EFFECT_AT", opPlaySoundAt },
		{ "SOUND_PLAY_NAMED", opPlaySoundOf },
		{ "EVA_SET_ENABLED_DISABLED", opEvaEnabled },
		{ "PATH_MUSIC_PLAY_EVENT", opPathMusic },
		{ "PATH_MUSIC_STOP_MUSIC", [](const RA3ScriptAction *) { RA3Music::stop(0); } },		// 0x556610: the game's own may start again
		{ "PATH_MUSIC_FADE_OUT_MUSIC", [](const RA3ScriptAction *a) {		// 0x556620
			RA3Music::fadeLevel(false, actReal(a, 0, 1.0f)); } },
		{ "PATH_MUSIC_FADE_IN_MUSIC", [](const RA3ScriptAction *a) { RA3Music::fadeLevel(true, actReal(a, 0, 1.0f)); } },		// 0x556640
		{ "SOUND_DISABLE_TYPE", [](const RA3ScriptAction *a) { opSoundAllowed(a, FALSE); } },
		{ "SOUND_ENABLE_TYPE", [](const RA3ScriptAction *a) { opSoundAllowed(a, TRUE); } },
		{ "SOUND_ENABLE_ALL", [](const RA3ScriptAction *) { state().disabledSoundEvents.clear(); } },		// 0x5567C0, 0x5046D0
		{ "MUSIC_SET_TRACK", [](const RA3ScriptAction *a) { opMusicTrack(a, actBool(a, 1), actBool(a, 2)); } },
		{ "MUSIC_PLAY_TRACK_FINITE_TIMES", [](const RA3ScriptAction *a) { opMusicTrack(a, actBool(a, 2), actBool(a, 3)); } },
		{ "AUDIO_POP_MUSIC", opNothing },		// 0x512BF0: nothing was pushed (no official map does)
		{ "AUDIO_MAKE_SOUND_IMMUNE_TO_FADE", opSoundImmuneToFade },
		{ "AUDIO_FADE_VOLUME", opFadeVolume },
		{ "SET_UNIT_REFERENCE", opSetUnitReference },
		{ "UNIT_EXECUTE_SEQUENTIAL_SCRIPT_LOOPING", opUnitSequenceLooping },
		{ "SET_COUNTER_TO_NUMBER_OBJECTS_PLAYER_OWNS_WITH_KINDOF", opKindToCounter },
		{ "NAMED_GARRISON_NEAREST_BUILDING", opNamedGarrisonNearest },
		{ "TEAM_MOVE_TO_NEAREST_OBJECT_OF_KINDOF_OWNED_BY_PLAYER", opTeamMoveToNearestKind },
		{ "TEAM_MOVE_TO_NEAREST_OBJECT_OF_TYPE_OWNED_BY_PLAYER", opTeamMoveToNearestOwned },
		{ "TEAM_LOAD_TRANSPORTS", opTeamLoadTransports },
		{ "UNIT_GUARD_OBJECT", opUnitGuardObject },
		{ "UNIT_GUARD_AREA_FROM_POSITION", opUnitGuardAreaFrom },
		{ "UNIT_ATTACK_MOVE_TOWARDS_NEAREST_OBJECT_TYPE", opUnitAttackMoveTowards },
		{ "TEAM_ALL_USE_COMMANDBUTTON_ON_NEAREST_ENEMY_UNIT", opTeamCommandOnNearestEnemy },
		{ "TEAM_WANDER", opTeamWander },
		{ "NAMED_SET_SLEEP_STATUS", [](const RA3ScriptAction *a) { setAsleep(resolveUnit(actStr(a, 0)), actBool(a, 1)); } },	// 0x58E5C0
		{ "TEAM_SET_SLEEP_STATUS", opTeamSleep },
		{ "TEAM_DELETE_LIVING", [](const RA3ScriptAction *a) { deleteTeam(a, TRUE); } },		// 0x847DF0
		{ "TEAM_CLEAR_MODELCONDITION", opTeamClearModelCondition },
		{ "UNIT_GAIN_LEVEL", opUnitGainLevel },
		{ "UNIT_SET_EXPERIENCE_POINTS", opUnitExperience },
		{ "UNIT_SET_MAX_LEVEL", opUnitMaxLevel },
		{ "TERRAIN_RENDER_DISABLE", [](const RA3ScriptAction *a) { state().terrainHidden = actBool(a, 0); } },		// 0x556710
		{ "CAMERA_TETHER_NAMED", opCameraTether },
		{ "TEAM_FLASH_WHITE", [](const RA3ScriptAction *a) {
			const Color white = 0xFFFFFFFF;
			flashTeam(a, &white); } },
		{ "PLAY_SOUND_EFFECT_AT_TEAM", opPlaySoundAtTeam },
		{ "SOUND_AMBIENT_PAUSE", [](const RA3ScriptAction *) { if (TheAudio) TheAudio->pauseAmbient(TRUE); } },		// 0x5AE1A0
		{ "SOUND_AMBIENT_RESUME", [](const RA3ScriptAction *) { if (TheAudio) TheAudio->pauseAmbient(FALSE); } },
		{ "PATH_MUSIC_ENABLE_RESUME_SYSTEM", [](const RA3ScriptAction *) { RA3AudioSettings4::letDynamicMusicGoOn(); } },		// 0x556600
		{ "SUSPEND_BACKGROUND_SOUNDS", [](const RA3ScriptAction *) { if (TheAudio) TheAudio->pauseAudio(AudioAffect_Sound); } },		// 0x5AE1A0
		{ "RESUME_BACKGROUND_SOUNDS", [](const RA3ScriptAction *) { if (TheAudio) TheAudio->resumeAudio(AudioAffect_Sound); } },
		{ "UNIT_TELEPORT_TO_WAYPOINT", [](const RA3ScriptAction *a) {
			teleport(resolveUnit(actStr(a, 0)), TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr); } },
		{ "NAMED_FLASH", [](const RA3ScriptAction *a) { flash(unitOrRemains(actStr(a, 0)), actInt(a, 1, 0), nullptr); } },
		{ "NAMED_FLASH_WHITE", [](const RA3ScriptAction *a) {
			const Color white = 0xFFFFFFFF;
			flash(unitOrRemains(actStr(a, 0)), actInt(a, 1, 0), &white); } },
		{ "TEAM_FLASH", opTeamFlash },
		{ "NAMED_OUTLINE", opNamedOutline },
		{ "FLASH_UI_UNIT_ABILITY_BUTTON", [](const RA3ScriptAction *a) {		// 0x57E160, 0xA9F240: whoever has the button, not the unit the script names
			RA3Tutorial::setFlashAbilityButton("", INVALID_ID, actStr(a, 1).str(), actBool(a, 2) != FALSE); } },
		{ "DISABLE_UI_UNIT_ABILITY_BUTTON", [](const RA3ScriptAction *a) {		// 0x57E230, 0xA9EFF0
			RA3Tutorial::setDisableAbilityButton("", INVALID_ID, actStr(a, 1).str(), actBool(a, 2) != FALSE); } },
		{ "DISPLAY_COUNTDOWN_TIMER", [](const RA3ScriptAction *a) { showCounter(a, TRUE); } },
		{ "DISPLAY_COUNTER", [](const RA3ScriptAction *a) { showCounter(a, FALSE); } },
		{ "HIDE_COUNTDOWN_TIMER", opHideCounter },
		{ "HIDE_COUNTER", opHideCounter },
		{ "CREATE_NAMED_ON_TEAM_AT_WAYPOINT", [](const RA3ScriptAction *a) {
			createOnTeam(actStr(a, 0), actStr(a, 1), actStr(a, 2), actStr(a, 3), 0.0f); } },
		{ "CREATE_NAMED_ON_TEAM_AT_WAYPOINT_WITH_ORIENTATION", [](const RA3ScriptAction *a) {
			createOnTeam(actStr(a, 0), actStr(a, 1), actStr(a, 2), actStr(a, 3), actReal(a, 4, 0.0f)); } },
		{ "CREATE_UNNAMED_ON_TEAM_AT_WAYPOINT", [](const RA3ScriptAction *a) {
			createOnTeam(AsciiString::TheEmptyString, actStr(a, 0), actStr(a, 1), actStr(a, 2), 0.0f); } },
		{ "CREATE_UNNAMED_ON_TEAM_AT_WAYPOINT_WITH_ORIENTATION", [](const RA3ScriptAction *a) {
			createOnTeam(AsciiString::TheEmptyString, actStr(a, 0), actStr(a, 1), actStr(a, 2), actReal(a, 3, 0.0f)); } },
		{ "TEAM_SET_OVERRIDE_RELATION_TO_PLAYER", opTeamRelationToPlayer },
		{ "TEAM_SET_OVERRIDE_RELATION_TO_TEAM", opTeamRelationToTeam },
		{ "TEAM_TRANSFER_TO_PLAYER", opTeamTransferToPlayer },
		{ "PLAYER_TRANSFER_OWNERSHIP_PLAYER", opPlayerTransfer },
		{ "UNIT_SET_TEAM", [](const RA3ScriptAction *a) { handOver(resolveUnit(actStr(a, 0)), resolveTeam(actStr(a, 1))); } },
		{ "NAMED_TRANSFER_OWNERSHIP_PLAYER", [](const RA3ScriptAction *a) {
			if (Player *p = resolvePlayer(actStr(a, 1)))
				handOver(resolveUnit(actStr(a, 0)), p->getDefaultTeam()); } },
		{ "NAMED_HUNT", opNamedHunt },
		{ "TEAM_HUNT", opTeamHunt },
		{ "UNIT_KILL_ALL_IN_AREA", opKillAllInArea },
		{ "TEAM_TELEPORT_TO_WAYPOINT", opTeamTeleport },
		{ "TEAM_MOVE_TO_NEAREST_OBJECT_OF_TYPE", opTeamMoveToNearest },
		{ "ATTACK_MOVE_TEAM_TO", opTeamAttackMove },
		{ "ATTACK_MOVE_TEAM_TO_NEAREST_OBJECT_OF_TYPE_OF_PLAYER", opTeamAttackMoveToNearest },
		{ "TEAM_GARRISON_NEAREST_BUILDING", opTeamGarrisonNearest },
		{ "TEAM_SET_PLAYERS_NEAREST_UNIT_OF_TYPE_TO_REFERENCE", opTeamNearestToReference },
		{ "SET_PLAYER_OWNERSHIP_OF_TYPE_COUNTER_INCLUDE_DEAD", opOwnershipWithDeadToCounter },
		{ "UNIT_ALLOW_AI_AUTOACQUIRE", opUnitAllowAutoAcquire },
		{ "TEAM_ALLOW_AI_AUTOACQUIRE", opTeamAllowAutoAcquire },
		{ "PLAYER_ALLOW_AI_AUTOACQUIRE", opPlayerAllowAutoAcquire },
		{ "PLAY_SOUND_AS_IF_IT_WAS_AN_EVA_EVENT", opSpeech },
		{ "PLAY_SOUND_AS_IF_IT_WAS_AN_EVA_EVENT_WITH_SUBTITLE", opSpeechWithSubtitle },
		{ "PLAY_SOUND_AS_AI_COCOMMANDER_DIALOG", opSpeech },
		{ "PLAY_SOUND_AS_AI_COCOMMANDER_DIALOG_WITH_SUBTITLE", opSpeechWithSubtitle },
		{ "MOVIE_PLAY_RADAR", opMovie },
		{ "MOVIE_PLAY_FULLSCREEN", opMovie },
		{ "MOVE_CAMERA_TO", opMoveCamera },
		{ "PLAYER_CAMERA_MOVE_TO", opPlayerMoveCamera },
		{ "SETUP_CAMERA", opSetupCamera },
		{ "ROTATE_CAMERA", opRotateCamera },
		{ "PITCH_CAMERA", opPitchCamera },
		{ "DISABLE_INPUT", opDisableInput },
		{ "ENABLE_INPUT", opEnableInput },
		{ "LINK_MISSION_OBJECTIVE_TO_OBJECT", [](const RA3ScriptAction *a) { linkObjective(a, FALSE, FALSE); } },
		{ "LINK_MISSION_OBJECTIVE_TO_WAYPOINT", [](const RA3ScriptAction *a) { linkObjective(a, TRUE, FALSE); } },
		{ "LINK_MISSION_OBJECTIVE_TO_OBJECT_WITH_CATEGORY", [](const RA3ScriptAction *a) { linkObjective(a, FALSE, TRUE); } },
		{ "LINK_MISSION_OBJECTIVE_TO_WAYPOINT_WITH_CATEGORY", [](const RA3ScriptAction *a) { linkObjective(a, TRUE, TRUE); } },
		{ "LINK_MISSION_HOT_SPOT_TO_OBJECT", [](const RA3ScriptAction *a) { linkHotSpot(a, FALSE); } },
		{ "LINK_MISSION_HOT_SPOT_TO_WAYPOINT", [](const RA3ScriptAction *a) { linkHotSpot(a, TRUE); } },
		{ "SET_MISSION_HOT_SPOT_VISIBILITY", [](const RA3ScriptAction *a) {
			RA3Tutorial::showHotSpot(actStr(a, 0).str(), actBool(a, 1) != FALSE); } },
	};
	return s_actions;
}

/// 0x583A70, 0x57B130, 0x583AB0, 0x583B30: which team has them says who plays with them (RA3AIPlayer::rebind)
const std::unordered_map<std::string, CheckedAction> &aiTeamActions()
{
	static const std::unordered_map<std::string, CheckedAction> s_actions = {
		{ "UNIT_AI_TRANSFER", [](const RA3ScriptAction *a) {
			Object *u = resolveUnit(actStr(a, 0));
			if (RA3AIPlayer *computer = u ? RA3AIPlayer::of(u->getControllingPlayer()) : nullptr)
				computer->transferUnit(u, actBool(a, 1)); } },
		{ "TEAM_AI_TRANSFER", [](const RA3ScriptAction *a) {
			Team *team = resolveTeam(actStr(a, 0));
			if (RA3AIPlayer *computer = team ? RA3AIPlayer::of(team->getControllingPlayer()) : nullptr)
				computer->transferTeam(team, actBool(a, 1)); } },
		{ "UNIT_AI_TRANSFER_ALL", [](const RA3ScriptAction *a) {
			for (Player *p : playersOf(a, 0))
				if (RA3AIPlayer *computer = RA3AIPlayer::of(p))
					computer->transferAll(actBool(a, 1), TRUE); } },
		{ "SKIRMISH_AI_TRANSFER_ALL", [](const RA3ScriptAction *a) {
			for (Player *p : playersOf(a, 0))
				if (RA3AIPlayer *computer = RA3AIPlayer::of(p))
					computer->transferAll(actBool(a, 1), FALSE); } },
	};
	return s_actions;
}

/// 0x586100: then every human player looks for his partner again
void opAllowCoop(const RA3ScriptAction *a)
{
	for (Player *p : playersOf(a, 0))
		if (RA3AIPlayer *computer = RA3AIPlayer::of(p))
			computer->setCoopAllowed(actBool(a, 1));
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		if (plays(p) && p->getPlayerType() == PLAYER_HUMAN && p->getPlayerTemplate())
			chooseCoopPartner(p);
	}
}

Bool runCheckedAction(const RA3ScriptAction *a)
{
	if (!opsOn())
		return FALSE;
	if (RA3AI::coopPartnerOn() && a->getRA3Name().compareNoCase("PLAYER_ALLOWED_TOBE_COOPAI") == 0)
	{
		opAllowCoop(a);
		return TRUE;
	}
	if (RA3AI::skirmishTeamOn())
	{
		const auto own = aiTeamActions().find(a->getRA3Name().str());
		if (own != aiTeamActions().end())
		{
			own->second(a);
			return TRUE;
		}
	}
	const auto it = checkedActions().find(a->getRA3Name().str());
	if (it == checkedActions().end())
		return FALSE;
	it->second(a);
	return TRUE;
}
