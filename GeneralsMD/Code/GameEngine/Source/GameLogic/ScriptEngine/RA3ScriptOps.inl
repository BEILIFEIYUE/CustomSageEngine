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

/// 0x5856F0, 0x841FB0, 0x845A30: every building of the one player's faction (the template's +32, +36 and his +36, +40) on that list, or off it
void opAllowDisallowAllBuildings(const RA3ScriptAction *a)
{
	const Player *p = resolvePlayer(actStr(a, 0));
	if (p == nullptr)
		return;
	std::set<std::string> &list = state().disallowedBuildings[p->getPlayerIndex()];
	for (const ThingTemplate *type = TheThingFactory->firstTemplate(); type != nullptr; type = type->friend_getNextTemplate())
	{
		if (!type->isKindOf(KINDOF_STRUCTURE) || type->getDefaultOwningSide() != p->getSide())
			continue;
		const std::string name = RA3Tutorial::normalizeName(type->getName().str());
		if (actBool(a, 1))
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

/// 0x5A8C36 -> 0x580300: the place an object falls towards when it topples
void opNamedSetToppleDirection(const RA3ScriptAction *a)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TOPPLE_POINT_OLD");
	if (a->getNumParameters() < 2 || (old != nullptr && old[0] == '1') || Sage::tiberiumGame())
		return;
	const Object *u = resolveUnit(actStr(a, 0));
	Coord3D place;
	a->getParameter(1)->getCoord3D(&place);
	TheScriptEngine->setToppleDirection(u != nullptr ? u->getName() : actStr(a, 0), &place);
}

/// 0x5835F0 and its kin: every player the name stands for
void opSetCanBuildBase(const RA3ScriptAction *a, Bool on)
{
	for (Player *p : playersOf(a, 0))
		p->setCanBuildBase(on);
}

/// 0x583690, 0x83C170: the first player may build in the others' build areas, or no more
void opSetAllyBuildability(const RA3ScriptAction *a)
{
	RA3Player *who = RA3Player::of(resolvePlayer(actStr(a, 0)));
	UnsignedInt owners = 0;
	for (const Player *p : playersOf(a, 1))
		owners |= 1u << p->getPlayerIndex();
	if (who != nullptr)
		who->openBuildAreas(owners, actBool(a, 2));
}

/// 0x5837E0 (his +260)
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

/// 0x584800: all of it goes (0x84C9E0), then the amount comes (0x84CA30)
void opSetMoney(const RA3ScriptAction *a)
{
	const ScriptMoney scope;
	const Int amount = actInt(a, 1, 0);
	const Bool parity = opParityOn();
	for (Player *p : playersOf(a, 0))
	{
		Money *purse = p->getMoney();
		purse->withdraw(purse->countMoney(), parity);
		if (amount > 0)
			purse->deposit(static_cast<UnsignedInt>(amount), parity, parity);
	}
}

/// 0x5848E0: less than nothing is taken away (0x84CA30: playSound=1, scorekeeper=0)
void opGiveMoney(const RA3ScriptAction *a)
{
	const ScriptMoney scope;
	const Int amount = actInt(a, 1, 0);
	for (Player *p : playersOf(a, 0))
	{
		if (amount < 0)
			p->getMoney()->withdraw(static_cast<UnsignedInt>(-amount));
		else
			p->getMoney()->deposit(static_cast<UnsignedInt>(amount), TRUE, !opParityOn());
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
		{
			power->doSpecialPowerAtLocation(wp->getLocation(), INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
			if (opParityOn())
				return;		// (0x584960: stops at the first matching player that owns the power)
		}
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
	Object *u = statusModelCondParityOn() ? unitOrRemains(actStr(a, 0)) : resolveUnit(actStr(a, 0));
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
	if (!u)
		return;
	if (word.compareNoCase("TEMPORARILY_BUSY") == 0)
	{
		if (opParityOn())
		{
			if (on)
				u->setDisabled(DISABLED_AWESTRUCK);
			else
				u->clearDisabled(DISABLED_AWESTRUCK);
		}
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
		{ "INFILTRATED", DISABLED_HACKED },
	};
	DisabledType type = DISABLED_DEFAULT;
	for (const auto &t : s_types)
	{
		if (!opParityOn() && strcmp(t.word, "INFILTRATED") == 0)
			continue;
		if (word.compareNoCase(t.word) == 0)
			type = &t == s_types ? RA3ObjectExtension::userParalyzed() : t.type;	// (the first: USER_PARALYZED)
	}
	if (on)
	{
		u->setDisabled(type);
		if (opParityOn() && type == DISABLED_UNMANNED && ThePlayerList && ThePlayerList->getNeutralPlayer())
			u->setTeam(ThePlayerList->getNeutralPlayer()->getDefaultTeam());	// (0x7AE860)
	}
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
		if (opParityOn())
		{
			if (Object *attacker = const_cast<Object *>(lastAttackerOf(obj)))
				notifyObjectKilled(obj, attacker);		// (0x79F420 -> 0x75D230: credit last attacker before fleeing/dying)
		}
		if (RA3RunOffMapBehavior *away = RA3RunOffMapBehavior::of(obj))
		{
			if (opParityOn())
				if (Object *container = obj->getContainedBy())
					if (ContainModuleInterface *cm = container->getContain())
						cm->removeFromContain(obj, TRUE);
			away->triggerRunOffMap();
		}
		else
		{
			if (opParityOn())
				if (BodyModuleInterface *body = obj->getBodyModule())
					body->setIndestructible(FALSE);		// (0x79EA50 DAMAGE_UNRESISTABLE kills indestructible units too)
			obj->kill();
		}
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
	if (body && (opParityOn() || health > 0.0f))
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
	Object *u = resolveUnit(actStr(a, 0));
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	if (AIUpdateInterface *ai = u && wp ? u->getAIUpdateInterface() : nullptr)
	{
		if (opParityOn())
			leaveForOwnOrder(u, TRUE);		// (0x5915E0 -> 0x6D92D0 + 0x6DDED0)
		ai->aiFacePosition(wp->getLocation(), CMD_FROM_SCRIPT);
	}
}

void opFaceNamed(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	Object *target = resolveUnit(actStr(a, 1));
	if (AIUpdateInterface *ai = u && target ? u->getAIUpdateInterface() : nullptr)
	{
		if (opParityOn())
			leaveForOwnOrder(u, TRUE);		// (0x591580 -> 0x6D92D0 + 0x6DDED0)
		ai->aiFaceObject(target, CMD_FROM_SCRIPT);
	}
}

Bool namedOrdersOn();

/// 0x58ECD0: finds its way from point to point, as an ordinary order; only NAMED_FOLLOW_WAYPOINTS_EXACT goes straight. It leaves its group first
void opFollowWaypointsStartingAt(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	AIUpdateInterface *ai = u ? u->getAIUpdateInterface() : nullptr;
	if (!ai || !TheTerrainLogic)
		return;
	Waypoint *start = TheTerrainLogic->getWaypointByName(actStr(a, 2));
	if (!start)
		start = TheTerrainLogic->getClosestWaypointOnPath(u->getPosition(), actStr(a, 1));
	if (!start)
		return;
	if (namedOrdersOn())
		leaveForOwnOrder(u, FALSE);
	ai->aiFollowWaypointPath(start, CMD_FROM_SCRIPT);
}

// ---- orders to teams

/// 0x83C8D0 -> 0x8217C0: the members of a team that take the scripts' orders, in join order (oldest-first):
/// with an AI (or STRUCTURE | ALWAYS_SELECTABLE | SPELL_BOOK), finished, and no one's slave; leaves old AIGroup (0x6FCD20).
std::vector<Object *> commandableMembers(Team *team, Bool buildingsToo = FALSE)
{
	std::vector<Object *> members;
	if (!team)
		return members;
	if (opParityOn())
	{
		for (Object *m : RA3Team::membersInOrder(team))
		{
			if (!m || m->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			const Bool allowedWithoutAI = m->isKindOf(KINDOF_STRUCTURE) || m->isKindOf(KINDOF_ALWAYS_SELECTABLE)
				|| objectMatchesKindOfName(m, "SPELL_BOOK");
			if (!m->getAIUpdateInterface() && !allowedWithoutAI)
				continue;
			SlavedUpdateInterface *slave = nullptr;
			for (BehaviorModule **b = m->getBehaviorModules(); *b && !slave; ++b)
				slave = (*b)->getSlavedUpdateInterface();
			if (!slave || slave->getSlaverID() == INVALID_ID)
			{
				m->leaveGroup();
				members.push_back(m);
			}
		}
		return members;
	}
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		Object *m = it.cur();
		if (!m || (!m->getAIUpdateInterface() && !(buildingsToo && m->isKindOf(KINDOF_STRUCTURE))) || m->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			continue;
		SlavedUpdateInterface *slave = nullptr;
		for (BehaviorModule **b = m->getBehaviorModules(); *b && !slave; ++b)
			slave = (*b)->getSlavedUpdateInterface();
		if (!slave || slave->getSlaverID() == INVALID_ID)
			members.push_back(m);
	}
	return members;
}

/// a team that gets one order. The group is made only for what still asks for one (Generals' group orders, by their switches)
class TeamOrder
{
public:
	explicit TeamOrder(const std::vector<Object *> &members) : m_members(members)
	{
		if (!RA3GroupOrders::withoutGroups())
			gather();
	}
	explicit operator bool() const { return m_group || !m_members.empty(); }
	AIGroupPtr operator->()
	{
		if (!m_group)
			gather();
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
	void gather()
	{
		m_group = TheAI->createGroup();
		for (size_t i = 0; m_group && i < m_members.size(); ++i)
			m_group->add(m_members[i]);
	}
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

/// 0x805640: every member's place in the team as it stands now, for the orders that keep the formation. 0x82C6F0, "as a team" without one: only that they
/// have none; a place given before stays (0x820360 goes by it). GGC_RA3_TEAM_WAY_PLACES_OLD=1: it is taken away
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
		if (keep || !RA3GroupOrders::teamPlacesOn())
			m->setFormationOffset(offset);
	}
}

/// 0x8150E0: filters out HELD, non-AI, no current locomotor, or IMMOBILE members before computing formation places (0x82C760)
std::vector<Object *> filterFormationMovers(const std::vector<Object *> &members)
{
	std::vector<Object *> movers;
	for (Object *m : members)
	{
		AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr;
		if (!ai || m->isDisabledByType(DISABLED_HELD) || m->isKindOf(KINDOF_IMMOBILE) || !ai->getCurLocomotor())
			continue;
		movers.push_back(m);
	}
	return movers;
}

/// 0x57A480: along a path, everyone for himself, as a team, or as a team in its present formation
void followPath(Team *team, Waypoint *start, Bool asTeam, Bool inFormation)
{
	std::vector<Object *> members = commandableMembers(team);
	if (opParityOn() && inFormation)
		members = filterFormationMovers(members);
	if (!start || members.empty())
		return;
	if (asTeam || inFormation)
		setTeamPlaces(members, inFormation);
	for (Object *m : members)
	{
		AIUpdateInterface *ai = m->getAIUpdateInterface();
		if (!ai)
			continue;
		if (asTeam || inFormation)
			ai->aiFollowWaypointPathAsTeam(start, CMD_FROM_SCRIPT);
		else
			ai->aiFollowWaypointPath(start, CMD_FROM_SCRIPT);
	}
}

/// 0x57A480 without a waypoint to start at
void opTeamFollowWaypoints(const RA3ScriptAction *a)
{
	if (Team *team = resolveTeam(actStr(a, 0)))
		followPath(team, pathStartOfTeam(team, actStr(a, 1)), actBool(a, 2), actBool(a, 3));
}

/// 0x57A480: from the waypoint of that name, if there is one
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
	{
		setTeamPlaces(members, TRUE);
		if (opParityOn())
			for (Object *m : members)
				m->setFormationID(NO_FORMATION_ID);		// (0x82C7E0 clears FormationID to 0 after computing offsets)
	}
	for (Object *m : members)
	{
		AIUpdateInterface *ai = m->getAIUpdateInterface();
		if (!ai)
			continue;
		if (asTeam)
			ai->aiFollowWaypointPathExactAsTeam(start, CMD_FROM_SCRIPT);
		else
			ai->aiFollowWaypointPathExact(start, CMD_FROM_SCRIPT);
	}
}

/// 0x57A600: fighting on the way
void opTeamAttackMoveFollowWaypoints(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	Waypoint *start = team ? pathStartOfTeam(team, actStr(a, 1)) : nullptr;
	const Bool inFormation = actBool(a, 3), asTeam = actBool(a, 2) || inFormation;
	std::vector<Object *> members = commandableMembers(team);
	if (opParityOn() && inFormation)
		members = filterFormationMovers(members);
	if (!start || members.empty())
		return;
	if (asTeam)
		setTeamPlaces(members, inFormation);
	for (Object *m : members)
	{
		AIUpdateInterface *ai = m->getAIUpdateInterface();
		if (!ai)
			continue;
		if (asTeam)
			ai->aiAttackFollowWaypointPathAsTeam(start, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		else
			ai->aiAttackFollowWaypointPath(start, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
	}
}

/// 0x58ED70
void opNamedAttackFollowWaypoints(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	AIUpdateInterface *ai = u ? u->getAIUpdateInterface() : nullptr;
	Waypoint *start = ai && TheTerrainLogic ? TheTerrainLogic->getClosestWaypointOnPath(u->getPosition(), actStr(a, 1)) : nullptr;
	if (start)
	{
		if (opParityOn())
			leaveForOwnOrder(u, FALSE);		// (0x58ED70 -> 0x6DDED0)
		ai->aiAttackFollowWaypointPath(start, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
	}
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
			if (AIUpdateInterface *ai = m->getAIUpdateInterface())
				ai->aiAttackTeam(victims, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// 0x58E720: out of its group first
void opNamedAttackTeam(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	const Team *victims = resolveTeam(actStr(a, 1));
	AIUpdateInterface *ai = u && victims ? u->getAIUpdateInterface() : nullptr;
	if (ai == nullptr)
		return;
	if (namedOrdersOn())
		leaveForOwnOrder(u, FALSE);
	ai->aiAttackTeam(victims, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// 0x58E780
void opTeamAttackNamed(const RA3ScriptAction *a)
{
	Object *victim = resolveUnit(actStr(a, 1));
	Team *team = resolveTeam(actStr(a, 0));
	const std::vector<Object *> members = commandableMembers(team);
	if (victim && !members.empty())
		if (TeamOrder group{members})
		{
			if (RA3GroupOrders::attacksOwn())
				RA3GroupOrders::attackNearestFirst(members, victim, CMD_FROM_SCRIPT, (opParityOn() && team) ? team->getControllingPlayer() : nullptr);
			else
				group->groupAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
}

/// 0x592630, 0x592670: there is no attack in it: who can go into the target does (engineers, spies)
void enterIfAble(Object *u, Object *target)
{
	const CanEnterType cap = opParityOn() ? CHECK_CAPACITY : DONT_CHECK_CAPACITY;
	if (u && target && u->getAIUpdateInterface() && TheActionManager->canEnterObject(u, target, CMD_FROM_SCRIPT, cap))
		u->getAIUpdateInterface()->aiEnter(target, CMD_FROM_SCRIPT);
}

/// 0x58EEF0: the original's does nothing (0x868E90 is a bare return)
void opNothing(const RA3ScriptAction *)
{
}

// ---- commands of the units

/// GGC_RA3_SCRIPT_COMMANDS_OLD=1: a script's command to attack on the way or to fetch does nothing, and an upgrade is not asked about
Bool scriptCommandsOn()
{
	return sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_COMMANDS_OLD"));
}

/// 0x78E430, E1: what its queue does not ask itself: a wall's upgrade not on a wreck; what it needs, but for a computer player without a skirmish AI
Bool mayResearch(const Object *u, const RA3UpgradeTemplate *upgrade)
{
	const Player *player = u->getControllingPlayer();
	const BodyModuleInterface *body = u->getBodyModule();
	if (body != nullptr && body->getDamageState() == BODY_RUBBLE && objectMatchesKindOfName(u, "WALL_UPGRADE"))
		return FALSE;
	return player == nullptr || (player->getPlayerType() == PLAYER_COMPUTER && RA3AIPlayer::of(player) == nullptr) || upgrade->allows(u);
}

/// 0x7904E0: what a command does, given by a script
void carryOutCommand(Object *u, const RA3UIData::Command &rc, Object *target, const Coord3D *place)
{
	AIUpdateInterface *ai = u->getAIUpdateInterface();
	if (rc.type == "SPECIAL_POWER")
	{
		const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(rc.power.c_str());
		RA3SpecialPowerModule *power = sp ? RA3ObjectExtension::specialPowerModule(u, sp) : nullptr;
		if (!power)
			return;
		if (target)
			power->doSpecialPowerAtObject(target, COMMAND_FIRED_BY_SCRIPT);
		else if (place)
			power->doSpecialPowerAtLocation(place, INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
		else
			power->doSpecialPower(COMMAND_FIRED_BY_SCRIPT);
	}
	else if (rc.type == "EVACUATE")
	{
		// GGC_RA3_JET_EVACUATE_OLD=1: any above the ground, not only one that flies (status 7)
		const Bool flies = Sage::isRedAlert3Family() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_JET_EVACUATE_OLD")) ? u->isAirborneTarget() : u->isAboveTerrain();
		if (ai && u->isKindOf(KINDOF_AIRCRAFT) && flies)
		{
			Coord3D below = *u->getPosition();
			// (7904E0's EVACUATE: 85FA40, E1 + E2) onto the uppermost layer under it, as the player's. GGC_RA3_SCRIPT_EVAC_LAYER_OLD=1: the ground's
			const Bool onLayer = Sage::isRedAlert3Family() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_EVAC_LAYER_OLD"));
			below.z = onLayer ? TheTerrainLogic->getLayerHeight(below.x, below.y, TheTerrainLogic->getHighestLayerForDestination(&below))
				: TheTerrainLogic->getGroundHeight(below.x, below.y);
			ai->aiMoveToAndEvacuate(&below, CMD_FROM_SCRIPT);
		}
		else if (ai)
			ai->aiEvacuate(FALSE, CMD_FROM_SCRIPT);
		else if (ContainModuleInterface *contain = !scriptCommandsOn() || u->isKindOf(KINDOF_STRUCTURE) ? u->getContain() : nullptr)
			contain->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
	}
	else if (rc.type == "GARRISON_BUILDING" || rc.type == "CAPTURE_BUILDING")
	{
		if (ai && target)
			ai->aiEnter(target, CMD_FROM_SCRIPT);
	}
	else if (rc.type == "ATTACK_MOVE")		// (5724D0: command 15)
	{
		if (ai && place && scriptCommandsOn())
			ai->aiAttackMoveToPosition(place, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
	}
	else if (rc.type == "COLLECT")		// (71B540: command 62)
	{
		if (ai && target && scriptCommandsOn())
			RA3Collect::send(u, target, CMD_FROM_SCRIPT);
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
		RA3ProductionUpdate *production = RA3ProductionUpdate::upgradeQueueOf(u);
		if (upgrade && production && (!scriptCommandsOn() || mayResearch(u, upgrade)))
			production->queueRA3Upgrade(upgrade);
	}
}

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
		carryOutCommand(u, rc, target, place);
	}
}

/// 0x4DF930, 0x82D260, 0x82D340: for a team it is the command of that name, whether a member has the button or not (what it cannot do it does not)
void runTeamCommand(Object *u, const AsciiString &name, Object *target, const Coord3D *place)
{
	RA3UIData::Command rc;
	if (!mostUsedOn() || !RA3UIData::command(name.str(), rc))
		runUnitCommand(u, name, target, place);
	else if (u != nullptr && !u->isDisabled())
		carryOutCommand(u, rc, target, place);
}

/// 0x5982B0: so many of a hundred of the members that can use it
void opTeamPartCommand(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 1));
	RA3UIData::Command asked;
	if (mostUsedOn() && RA3UIData::command(actStr(a, 2).str(), asked))
	{
		// (0x4D8D60, 0x838540, 0x7D9DB0) who has its power, one without a target, and may use it now; charged or not, with the button or not
		const RA3SpecialPowerTemplate *sp = asked.power.empty() || (asked.options & 0x107) != 0 ? nullptr : resolveSpecialPowerTemplate(asked.power.c_str());
		std::vector<Object *> able;
		if (team && sp)
		{
			if (opParityOn())
			{
				for (Object *m : RA3Team::membersInOrder(team))
					if (m && !m->isDisabled() && RA3ObjectExtension::specialPowerModule(m, sp)
						&& RA3SpecialPowerModule::ra3TargetValid(m, sp, nullptr, nullptr, nullptr))
						able.push_back(m);
			}
			else
			{
				for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
					if (RA3ObjectExtension::specialPowerModule(it.cur(), sp) && RA3SpecialPowerModule::ra3TargetValid(it.cur(), sp, nullptr, nullptr, nullptr))
						able.push_back(it.cur());
			}
		}
		const Real most = std::ceil(able.size() * actReal(a, 0, 100.0f) * 0.01f);
		for (size_t i = 0; i < able.size() && static_cast<Real>(i) < most; ++i)
			runTeamCommand(able[i], actStr(a, 2), nullptr, nullptr);
		return;
	}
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

/// 0x597690: somebody alive has the name already (the dead do not keep it)
Bool nameTaken(const AsciiString &name)
{
	const Object *holder = name.isNotEmpty() ? resolveUnit(name) : nullptr;
	return holder != nullptr && !holder->isEffectivelyDead();
}

/// 0x597690: what a script made has the name as it is written. GGC_RA3_SCRIPT_NAMES_OLD=1: without the player in front of it, and a reference too
void nameMadeObject(const AsciiString &name, Object *obj)
{
	if (exactNames())
	{
		transferObjectName(name, obj);
		return;
	}
	const char *slash = strchr(name.str(), '/');
	const AsciiString own(slash && slash[1] ? slash + 1 : name.str());
	transferObjectName(own, obj);
	setUnitReference(name, obj);
	setUnitReference(own, obj);
}

/// 0x59A700, 0x597690: where the other one is, facing east; none when there is one of that name, or no such team
void opSpawnAtNamed(const RA3ScriptAction *a)
{
	const AsciiString &name = actStr(a, 0);
	const Object *at = unitOrRemains(actStr(a, 3));
	const ThingTemplate *what = resolveThingTemplate(actStr(a, 1).str());
	if (opParityOn() && (!at || !what || nameTaken(name)))
		return;		// (0x597690: check before resolveTeam(..., TRUE) to avoid premature team creation)
	Team *team = resolveTeam(actStr(a, 2), TRUE);
	if (!at || !what || !team || nameTaken(name))
		return;
	Object *obj = TheThingFactory->newObject(what, team);
	if (!obj)
		return;
	if (RA3ObjectExtension::purchasePriceOn() && obj->getControllingPlayer())
		RA3ObjectExtension::setPurchasePrice(obj, static_cast<Real>(what->calcCostToBuild(obj->getControllingPlayer())));
	obj->setPosition(at->getPosition());
	obj->setOrientation(0.0f);
	obj->setProducer(nullptr);
	if (opParityOn() && RA3Pathfinder::get() != nullptr)
		RA3Pathfinder::get()->ra3ClaimBirthPlace(obj, *at->getPosition());
	MapScriptState &st = state();
	if (name.isNotEmpty() && (opParityOn() || name.compareNoCase("<This Object>") != 0))
		nameMadeObject(name, obj);
	st.populatedTeams.insert(team);
	if (team->getPrototype())
		st.createdTeamProtos.insert(team->getPrototype());
	if (opParityOn())
	{
		notifyObjectReady(obj);		// (0x597690: j_Object_wakeModules)
		st.lastCreated = obj->getID();
	}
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
		runTeamCommand(m, actStr(a, 1), nullptr, nullptr);
}

void opTeamCommandAtWaypoint(const RA3ScriptAction *a)
{
	if (const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr)
		for (Object *m : commandableMembers(resolveTeam(actStr(a, 0))))
			runTeamCommand(m, actStr(a, 1), nullptr, wp->getLocation());
}

/// 0x584C80, 0x82D430
void opTeamCommandOnNamed(const RA3ScriptAction *a)
{
	Object *target = mostUsedOn() ? resolveUnit(actStr(a, 2)) : nullptr;
	if (target)
		for (Object *m : commandableMembers(resolveTeam(actStr(a, 0))))
			runTeamCommand(m, actStr(a, 1), target, nullptr);
}

// ---- into containers at once

/// GGC_RA3_SCRIPT_SETTLE_OLD=1: who is put into something at once stays idle there, and nothing is done with what holds nobody
Bool settleOn() { return sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_SETTLE_OLD")); }

/// (0x572D80) command 82 from the script, root state 77: whoever was put into something looks for targets from there
void settleInside(Object *passenger)
{
	AIUpdateInterface *ai = settleOn() ? passenger->getAIUpdateInterface() : nullptr;
	SageMachine *machine = ai ? dynamic_cast<SageMachine *>(ai->getRootStateMachine()) : nullptr;
	const StateID root = machine ? machine->rootForCommand(SageFsm::CMD_GARRISON) : INVALID_STATE_ID;
	if (root == INVALID_STATE_ID || !machine->isNative(root) || !passenger->getContainedBy())
		return;
	ai->friend_setLastCommandSource(CMD_FROM_SCRIPT);
	machine->enterGameState(root);
}

/// 0x7B4B40, 0x573730: no question whether it fits; who is inside something stays there
Bool putInside(Object *passenger, Object *container)
{
	ContainModuleInterface *contain = container ? container->getContain() : nullptr;
	if (!passenger || !contain || passenger == container || passenger->getContainedBy())
		return FALSE;
	contain->addToContain(passenger);
	settleInside(passenger);
	return TRUE;
}

std::vector<Object *> membersOf(Team *team)
{
	return RA3Team::membersInOrder(team);
}

/// 0x58F860: into something that holds nobody he goes as he is told to enter it, if he may (0x83AC60)
void opNamedGarrisonInstantly(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0)), *into = resolveUnit(actStr(a, 1));
	if (settleOn() && u && into && !into->getContain())
	{
		if (u->getAIUpdateInterface() && TheActionManager->canEnterObject(u, into, CMD_FROM_SCRIPT, CHECK_CAPACITY))
			u->getAIUpdateInterface()->aiEnter(into, CMD_FROM_SCRIPT);
		return;
	}
	putInside(u, into);
}

/// 0x584610, 0x573730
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
	if (opParityOn())
	{
		std::vector<ObjectID> containerIds;
		for (const Object *c : containers)
			if (c)
				containerIds.push_back(c->getID());
		if (containerIds.empty())
			return;
		size_t next = 0;
		for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		{
			if (!m)
				continue;
			for (size_t tries = 0; tries < containerIds.size(); ++tries)
			{
				Object *container = TheGameLogic->findObjectByID(containerIds[next]);
				next = (next + 1) % containerIds.size();
				if (!container || !container->getContain())
					continue;
				putInside(m, container);	// (0x57B2B0 + 0x7B4B40: advances cursor 1 step on first valid container even if m is already contained)
				break;
			}
		}
		return;
	}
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
	const Player *p = opParityOn()
		? (ThePlayerList && TheNameKeyGenerator ? ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(actStr(a, 0))) : nullptr)
		: resolvePlayer(actStr(a, 0));
	const Object *book = p && sp ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr;
	if (RA3SpecialPowerModule *power = book ? RA3ObjectExtension::specialPowerModule(book, sp) : nullptr)
	{
		const Int deltaFrames = (opParityOn() ? actInt(a, 2, 0) : std::max(0, actInt(a, 2, 0))) * LOGICFRAMES_PER_SECOND;
		const Int now = static_cast<Int>(TheGameLogic->getFrame());
		power->setReadyFrame(static_cast<UnsignedInt>(std::max(0, now + deltaFrames)));
	}
}

/// 0x583090: the players' upgrades only
void opGivePlayerUpgrade(const RA3ScriptAction *a)
{
	const RA3UpgradeTemplate *upgrade = resolveUpgradeTemplate(actStr(a, 1).str());
	if (upgrade && upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
		for (Player *p : playersOf(a, 0))
			RA3Player::of(p)->addRA3Upgrade(upgrade, RA3_UPGRADE_STATUS_COMPLETE);
}

/// 0x57AFF0, 0x8480A0, 0x847F90: passengers get out first; NEVER_CULL_FOR_MP reverts to neutral, lured units return home, rest die
void opTeamKill(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	if (!team)
		return;
	if (opParityOn())
	{
		RA3Team::empty(team);
		std::vector<ObjectID> dying, kept, lured;
		for (Object *m : membersOf(team))
		{
			if (!m || m->isDestroyed() || m->isEffectivelyDead())
				continue;
			if (RA3GameObjectTemplate::isNamedKindOf(m->getTemplate(), "NEVER_CULL_FOR_MP"))
				kept.push_back(m->getID());
			else if (RA3LureObjectsUpdate::isLured(m))
				lured.push_back(m->getID());
			else if (m->getTeam() == team)
				dying.push_back(m->getID());
		}
		for (const ObjectID id : dying)
			if (Object *m = TheGameLogic->findObjectByID(id))
				if (!m->isEffectivelyDead())
				{
					if (BodyModuleInterface *body = m->getBodyModule())
						body->setIndestructible(FALSE);
					m->kill();
				}
		for (const ObjectID id : kept)
			if (Object *m = TheGameLogic->findObjectByID(id))
			{
				if (ThePlayerList && ThePlayerList->getNeutralPlayer())
					m->setTeam(ThePlayerList->getNeutralPlayer()->getDefaultTeam());
				m->clearModelConditionState(MODELCONDITION_CAPTURED);
			}
		for (const ObjectID id : lured)
			if (Object *m = TheGameLogic->findObjectByID(id))
				RA3LureObjectsUpdate::sendHome(m);
		return;
	}
	std::vector<ObjectID> ids;
	for (Object *m : membersOf(team))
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

void teamToPlayer(Team *from, Team *to);
void defectAsTeam(const std::vector<Object *> &members, Player *player, Bool along);

/** 0x597EA0: when another player's team takes them, they are his first, as with TEAM_TRANSFER_TO_PLAYER (0x853E90: their passengers too, and they stop);
	* then all go into the team but who is inside a HORDE. The team they come to is active from then on (and runs its own scripts, if it is new).
	* GGC_RA3_SCRIPT_MERGE_OWNER_OLD=1: into the team at once, whoever they are */
void opTeamMerge(const RA3ScriptAction *a)
{
	Team *to = resolveTeam(actStr(a, 1), TRUE);
	Team *from = resolveTeam(actStr(a, 0));
	if (!from || !to || from == to)
		return;
	const Bool original = sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_MERGE_OWNER_OLD"));
	const std::vector<Object *> members = membersOf(from);
	Player *taker = to->getControllingPlayer();
	if (original && taker && taker != from->getControllingPlayer() && taker->getDefaultTeam())
	{
		if (mostUsedOn() && TheGlobalData->m_ra3Only)		// (0x597F9F: 0x853E90 with 0)
			defectAsTeam(members, taker, FALSE);
		else
			teamToPlayer(from, taker->getDefaultTeam());
	}
	for (Object *m : members)
	{
		if (original && m->getContainedBy() && objectMatchesKindOfName(m->getContainedBy(), "HORDE"))
			continue;
		m->setTeam(to);
		refreshObjectTeamAppearance(m);
	}
	to->setActive();
}

void teamIdle(const RA3ScriptAction *a);

/// 0x5981C0 with 1, 0x597EA0: they stop, may be recruited, and go into the team their player gets things in
void opTeamStopAndDisband(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	if (!sidesOn() || !team)
		return;
	teamIdle(a);
	const std::vector<Object *> members = membersOf(team);
	for (Object *m : members)
		if (m->getAIUpdateInterface())
			m->getAIUpdateInterface()->setIsRecruitable(TRUE);
	Team *to = RA3Player::givenTeam(team->getControllingPlayer());
	if (!to || to == team)
		return;
	for (Object *m : members)
	{
		if (m->getContainedBy() && objectMatchesKindOfName(m->getContainedBy(), "HORDE"))
			continue;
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

Bool isInWorldForScriptQuery(const Object *obj)
{
	if (!obj || obj->getContainedBy() || obj->isDestroyed())
		return FALSE;
	if (!opParityOn())
		return TRUE;
	return !obj->isEffectivelyDead() && !obj->isKindOf(KINDOF_INERT)
		&& !RA3WeaponStatuses::isOn(obj, "NOT_IN_WORLD");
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
		if (opParityOn())
			middle.z += m->getPosition()->z / static_cast<Real>(alive.size());
	}
	MapScriptState &st = state();
	const auto isReferred = [&st](ObjectID id)
	{
		return std::any_of(st.unitRefs.begin(), st.unitRefs.end(), [id](const std::pair<const std::string, ObjectID> &ref) { return ref.second == id; });
	};
	const Bool use3D = opParityOn();
	const Object *best = nullptr;
	Real nearest = 0.0f;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != owner || !isInWorldForScriptQuery(obj)
			|| !(opParityOn() ? objectMatchesExactTypeOrList(obj, actStr(a, 0)) : objectMatchesTypeOrList(obj, actStr(a, 0))))
			continue;
		if (unnamedOnly && (obj->getName().isNotEmpty() || (!opParityOn() && isReferred(obj->getID()))))
			continue;
		const Real dx = obj->getPosition()->x - middle.x, dy = obj->getPosition()->y - middle.y;
		const Real dz = use3D ? (obj->getPosition()->z - middle.z) : 0.0f;
		const Real d2 = dx * dx + dy * dy + dz * dz;
		if (!best || d2 < nearest)
		{
			best = obj;
			nearest = d2;
		}
	}
	if (best)
		setUnitReference(actStr(a, 3), best);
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

PlayerMaskType maskOfPlayerToken(const AsciiString &token)
{
	std::vector<Player *> players;
	resolveTargetPlayers(token, players);
	players.erase(std::remove(players.begin(), players.end(), static_cast<Player *>(nullptr)), players.end());
	return maskOf(players);
}

/// 0x598400, 0x5957E0: a name stands for the first place it was given to, and that is revealed again
void opRevealPermanently(const RA3ScriptAction *a)
{
	if (opParityOn())
	{
		NamedShroudReveal reveal;
		reveal.waypointName = actStr(a, 0);
		if (const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(reveal.waypointName) : nullptr)
		{
			reveal.x = wp->getLocation()->x;
			reveal.y = wp->getLocation()->y;
		}
		reveal.radius = actReal(a, 1, 0.0f);
		reveal.playerToken = actStr(a, 2);
		reveal.playerMask = maskOf(playersOf(a, 2));
		const NamedShroudReveal &first = state().namedReveals.emplace(actStr(a, 3).str(), reveal).first->second;
		const PlayerMaskType mask = first.playerToken.isNotEmpty() ? maskOfPlayerToken(first.playerToken) : first.playerMask;
		if (mask == 0)
			return;
		if (first.area.isNotEmpty())
		{
			NamedShroudReveal cur = first;
			cur.playerMask = mask;
			lookAtArea(cur, TRUE);
		}
		else if (const Waypoint *wp = first.waypointName.isNotEmpty() && TheTerrainLogic ? TheTerrainLogic->getWaypointByName(first.waypointName) : nullptr)
			ThePartitionManager->doShroudReveal(wp->getLocation()->x, wp->getLocation()->y, first.radius, mask);
		else if (first.waypointName.isEmpty())
			ThePartitionManager->doShroudReveal(first.x, first.y, first.radius, mask);
		return;
	}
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
	if (opParityOn())
	{
		NamedShroudReveal reveal;
		reveal.area = actStr(a, 0);
		reveal.playerToken = actStr(a, 1);
		reveal.playerMask = maskOf(playersOf(a, 1));
		const NamedShroudReveal &first = state().namedReveals.emplace(actStr(a, 2).str(), reveal).first->second;
		const PlayerMaskType mask = first.playerToken.isNotEmpty() ? maskOfPlayerToken(first.playerToken) : first.playerMask;
		if (mask == 0)
			return;
		if (first.area.isNotEmpty())
		{
			NamedShroudReveal cur = first;
			cur.playerMask = mask;
			lookAtArea(cur, TRUE);
		}
		else if (const Waypoint *wp = first.waypointName.isNotEmpty() && TheTerrainLogic ? TheTerrainLogic->getWaypointByName(first.waypointName) : nullptr)
			ThePartitionManager->doShroudReveal(wp->getLocation()->x, wp->getLocation()->y, first.radius, mask);
		return;
	}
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

/// 0x83B300: the team that gets what a script gives a player: in a mission a computer's own of the map, which his skirmish AI takes nobody from
Team *teamToGiveTo(Player *player)
{
	const RA3Player *own = mostUsedOn() ? RA3Player::of(player) : nullptr;
	return own != nullptr ? own->getSpareTeam() : player->getDefaultTeam();
}

/** 0x853E90, 0x7AEDB0: each of the team goes over as one that defects, at once: what it makes is given up, it stops, what hangs on it hears of it.
	* along: who is inside goes along (and status 112, UNIT_WANTS_TO_REGARRISON, meanwhile: he stays there); else he is as with any other capture */
void defectAsTeam(const std::vector<Object *> &members, Player *player, Bool along)
{
	Team *to = teamToGiveTo(player);
	for (Object *m : members)
	{
		Player *owner = m->getControllingPlayer();
		if (to == nullptr || owner == nullptr || teamToGiveTo(owner) == to)
			continue;
		if (along)
			RA3WeaponStatuses::set(m, "UNIT_WANTS_TO_REGARRISON", TRUE);
		RA3ObjectExtension::defectWith(m, to, 0, FALSE, along);
		RA3WeaponStatuses::set(m, "UNIT_WANTS_TO_REGARRISON", FALSE);
	}
}

void opTeamTransferToPlayer(const RA3ScriptAction *a);

/// 0x584790: a name for several: the first. GGC_RA3_SCRIPT_MOSTUSED_OLD=1: only the team changes, and they stop
void opTeamDefects(const RA3ScriptAction *a)
{
	if (!mostUsedOn() || !TheGlobalData->m_ra3Only)
	{
		opTeamTransferToPlayer(a);
		return;
	}
	const std::vector<Player *> named = playersOf(a, 1);
	if (!named.empty())
		defectAsTeam(membersOf(resolveTeam(actStr(a, 0))), named.front(), TRUE);
}

/// 0x552920: a building out of nothing: that team's (0x552A1B), and it unpacks by itself
Object *buildNow(const ThingTemplate *what, Coord3D pos, Real angle, Player *owner)
{
	Object *obj = TheThingFactory->newObject(what, teamToGiveTo(owner), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
	if (!obj)
		return nullptr;
	if (RA3ObjectExtension::purchasePriceOn())
		RA3ObjectExtension::setPurchasePrice(obj, static_cast<Real>(what->calcCostToBuild(owner)));
	obj->setProducer(nullptr);
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	obj->setPosition(&pos);
	obj->setOrientation(angle);
	if (!opParityOn() || !objectMatchesKindOfName(obj, "WALL_PIECE"))
		RA3WeaponStatuses::set(obj, "PLACED_BY_PLAYER", TRUE);		// (0x552920: WALL_PIECE bit 152 skips PLACED_BY_PLAYER)
	TheTerrainLogic->flattenTerrain(obj);
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	obj->setPosition(&pos);
	RA3BuildabilityGrid::settleOnWater(obj);
	if (!opParityOn() || !objectMatchesKindOfName(obj, "WALL_SEGMENT"))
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

/// 0x996960, 0x559C60: the nearest of a type on the map (not one inside something); 3D for 0x559C60, 2D for 0x584D80/0x591210
Object *nearestOfType(const Coord3D &from, const AsciiString &typeOrList, const Player *owner = nullptr, Bool use3DForSingle = TRUE)
{
	const Bool parity = opParityOn();
	const Bool use3D = parity && use3DForSingle;
	const auto nearestOne = [&from, owner, parity, use3D](const AsciiString &type)
	{
		Object *best = nullptr;
		Real nearest = 0.0f;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!isInWorldForScriptQuery(obj) || (owner && obj->getControllingPlayer() != owner)
				|| !(parity ? objectMatchesExactTypeOrList(obj, type) : objectMatchesTypeOrList(obj, type)))
				continue;
			const Real dx = obj->getPosition()->x - from.x, dy = obj->getPosition()->y - from.y;
			const Real dz = use3D ? (obj->getPosition()->z - from.z) : 0.0f;
			const Real d2 = dx * dx + dy * dy + dz * dz;
			if (!best || d2 < nearest)
			{
				best = obj;
				nearest = d2;
			}
		}
		return best;
	};
	const auto list = (parity || isObjectListName(typeOrList)) ? state().objectLists.find(toLowerStr(typeOrList.str())) : state().objectLists.end();
	if (list == state().objectLists.end() && !isObjectListName(typeOrList))
		return nearestOne(typeOrList);
	Object *best = nullptr;
	Real nearest = 0.0f;
	const Bool list3D = !parity || use3DForSingle;
	if (list != state().objectLists.end())
		for (const std::string &type : list->second)
			if (Object *obj = nearestOne(AsciiString(type.c_str())))
			{
				const Real dx = obj->getPosition()->x - from.x, dy = obj->getPosition()->y - from.y;
				const Real dz = list3D ? (obj->getPosition()->z - from.z) : 0.0f;
				const Real d2 = dx * dx + dy * dy + dz * dz;
				if (!best || d2 < nearest)
				{
					best = obj;
					nearest = d2;
				}
			}
	return best;
}

std::vector<Object *> shownMembers(const std::vector<Object *> &members);

/// 0x5978B0: nothing for a name someone alive has, nor without the team
void createOnTeamAt(const AsciiString &name, const ThingTemplate *what, Team *team, const Coord3D &pos, Real angle)
{
	Player *owner = team ? team->getControllingPlayer() : nullptr;
	if (!what || !owner || !TheTerrainLogic)
		return;
	if (nameTaken(name))
		return;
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
		if (RA3Pathfinder::get() != nullptr)
			RA3Pathfinder::get()->ra3ClaimBirthPlace(obj, pos);
	}
	if (!obj)
		return;
	MapScriptState &st = state();
	if (name.isNotEmpty())
		nameMadeObject(name, obj);
	st.populatedTeams.insert(obj->getTeam());
	if (team->getPrototype() && (!opParityOn() || !what->isKindOf(KINDOF_STRUCTURE)))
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
	if (opParityOn() && nameTaken(name))
		return;		// (0x5978B0: check !nameTaken before resolveTeam(..., TRUE))
	Team *team = resolveTeam(teamName, TRUE);
	if (!team || !TheTerrainLogic)
		return;
	if (const Waypoint *wp = TheTerrainLogic->getWaypointByName(place))
		createOnTeamAt(name, resolveThingTemplate(type.str()), team, *wp->getLocation(), angle);
	else if (const Object *at = nearestOfType(middleOf(opParityOn() ? shownMembers(membersOf(team)) : membersOf(team)), place))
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

/// 0x7AECB0: what is inside goes along; it stops, unless its root AI state is 77 (UnitAIGarrisonedState, including open-contain vehicles)
void handPassengersTo(Object *container, Team *team)
{
	const ContainModuleInterface *contain = container ? container->getContain() : nullptr;
	const ContainedItemsList *items = contain ? contain->getContainedItemsList() : nullptr;
	if (!items)
		return;
	const std::vector<Object *> inside(items->begin(), items->end());
	for (Object *p : inside)
	{
		if (!p)
			continue;
		if (opParityOn())
		{
			handPassengersTo(p, team);		// (0x7AECB0: inner passengers first)
			p->setTeam(team);
			refreshObjectTeamAppearance(p);
			if (AIUpdateInterface *ai = p->getAIUpdateInterface())
			{
				if (ai->getMachineStateID() != 77)
					ai->aiIdle(CMD_FROM_AI);
			}
			continue;
		}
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

/// 0x57BB90: to one player, by his own name: a name that stands for others is nobody here
void opTeamRelationToPlayer(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const Player *p = exactNames() ? ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(actStr(a, 1))) : resolvePlayer(actStr(a, 1));
	if (team && p && a->getNumParameters() >= 3)
	{
		team->setOverridePlayerRelationship(p->getPlayerIndex(), parseScriptRelation(a->getParameter(2)));
		teamRelationSet(team);
	}
}

/// 0x57BA80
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
void teamToPlayer(Team *from, Team *to)
{
	for (Object *m : membersOf(from))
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

void opTeamTransferToPlayer(const RA3ScriptAction *a)
{
	Player *p = resolvePlayer(actStr(a, 1));
	if (p && p->getDefaultTeam())
		teamToPlayer(resolveTeam(actStr(a, 0)), p->getDefaultTeam());
}

void playerTransferAsBefore(Player *from, Player *to);		// RA3ScriptsOldActions.inl

/** 0x583910: one player's things, finished upgrades and money go to the other (0x852670, RA3Player::transferAssetsFromThat, which has its own switches).
	* GGC_RA3_SCRIPT_TRANSFER_OLD=1: the upgrades first, no queue is given up, the money as it is */
void opPlayerTransfer(const RA3ScriptAction *a)
{
	Player *from = resolvePlayer(actStr(a, 0)), *to = resolvePlayer(actStr(a, 1));
	if (!from || !to || (!opParityOn() && from == to) || !to->getDefaultTeam())
		return;
	if (sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_TRANSFER_OLD")))
	{
		const ScriptMoney scope;
		RA3Player::of(to)->transferAssetsFromThat(from);
	}
	else
		playerTransferAsBefore(from, to);
}

/// 0x58F0B0: no order at all: it is marked (model condition 388), and the player's computer, if he has one, may use it from now on (0x838820)
void opNamedHunt(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	if (u == nullptr || u->getAIUpdateInterface() == nullptr)
		return;
	if (namedOrdersOn())
		u->setModelConditionState(MODELCONDITION_MARKED_FOR_HUNT_TACTIC);
	Player *owner = u->getControllingPlayer();
	if (RA3AIPlayer *computer = owner ? RA3AIPlayer::of(owner) : nullptr)
	{
		u->setTeam(owner->getDefaultTeam());
		computer->transferUnit(u, TRUE);
	}
}

/// 0x57AA00: each of the team is marked; then a computer's team hunts (0x83E920, 0x8C8E60: who has nothing to do
/// attack-moves, 0x571F60, to where its target is then)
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

/// 0x592900: kills each matching player's SET_UNITS_AND_STRUCTURES (set 15) inside the trigger area
void opKillAllInArea(const RA3ScriptAction *a)
{
	const std::vector<Player *> players = playersOf(a, 0);
	PolygonTrigger *area = resolveTriggerArea(actStr(a, 1));
	if (!area)
		return;
	std::vector<ObjectID> ids;
	if (opParityOn())
	{
		forEachInSet(players, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
		{
			if (!obj->isEffectivelyDead() && isPointInsideTrigger(*obj->getPosition(), area))
				ids.push_back(obj->getID());
		});
	}
	else
	{
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (!obj->isEffectivelyDead() && std::find(players.begin(), players.end(), obj->getControllingPlayer()) != players.end()
				&& isPointInsideTrigger(*obj->getPosition(), area))
				ids.push_back(obj->getID());
	}
	for (const ObjectID id : ids)
		if (Object *obj = TheGameLogic->findObjectByID(id))
			if (!obj->isEffectivelyDead())
				obj->kill();
}

/// 0x54B120: once a frame at most; made when the frame is done ("" uses GUI:AUTOSAVENAME)
void opAutoSave(const RA3ScriptAction *a)
{
	MapScriptState &st = state();
	if (opParityOn())
	{
		const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0u;
		if (st.lastAutoSaveFrame == now)
			return;
		st.lastAutoSaveFrame = now;
		st.saveRequested = TRUE;
	}
	st.saveAsked = actStr(a, 0);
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

/// (0x82C830, before a sequential script is put behind a team: 0x59A9C0, 0x59E310) its whole group stops, with those inside what it has and what
/// its carriers sent out. GGC_RA3_SEQUENCE_STOP_OLD=1: its members alone, as before
Bool wholeGroupStops()
{
	return sage2ScriptsOn() && RA3GroupOrders::stopsOwn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SEQUENCE_STOP_OLD"));
}

void stopTeam(Team *team)
{
	if (wholeGroupStops())
		RA3GroupOrders::stop(commandableMembers(team, TRUE), CMD_FROM_SCRIPT, team->getControllingPlayer());
	else
		idleTeam(team);
}

/// (0x83CA00) the dead are no part of a team's middle. GGC_RA3_TEAM_MIDDLE_OLD=1: they are, as before
Bool countsForMiddle(const Object *member)
{
	return (!member->isEffectivelyDead() && !member->isDestroyed()) || !sage2ScriptsOn() || !scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_TEAM_MIDDLE_OLD"));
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
		Int counted = 0;
		for (const Object *m : all)
			if (countsForMiddle(m))
			{
				home.add(*m->getPosition());
				++counted;
			}
		if (counted > 0)
			home.scale(1.0f / static_cast<Real>(counted));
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
			if (AIUpdateInterface *ai = m->getAIUpdateInterface())
			{
				if (m->isAbleToAttack())
					ai->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
				else
					ai->aiMoveToPosition(&to, CMD_FROM_SCRIPT);
			}
		return;
	}
	const Coord3D middle = middleOf(members);
	const Bool together = members.size() > 1 && std::any_of(members.begin(), members.end(), keepsFormation);
	const Real dx = to.x - middle.x, dy = to.y - middle.y;
	const Real length = sqrtf(dx * dx + dy * dy);
	const Real along = length > 0.01f ? dx / length : 1.0f, across = length > 0.01f ? dy / length : 0.0f;
	for (Object *m : members)
	{
		AIUpdateInterface *ai = m->getAIUpdateInterface();
		if (!ai)
			continue;
		Coord3D place = to;
		if (together && keepsFormation(m))
		{
			const Real x = m->getPosition()->x - middle.x, y = m->getPosition()->y - middle.y;
			place.x += x * along - y * across;
			place.y += x * across + y * along;
		}
		if (m->isAbleToAttack())
			ai->aiAttackMoveToPosition(&place, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		else
			ai->aiMoveToPosition(&place, CMD_FROM_SCRIPT);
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
		if (!isInWorldForScriptQuery(obj) || !isExactlyOfType(obj, actStr(a, 1))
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
	Coord3D center = {0.0f, 0.0f, 0.0f};
	if (opParityOn())
	{
		center = middleOf(shownMembers(membersOf(team)));		// (0x84F1C0 -> 0x84F0C0)
	}
	else
	{
		std::vector<Object *> counted;
		for (Object *m : members)
			if (!m->isEffectivelyDead() && m->isSelectable())
				counted.push_back(m);
		center = middleOf(counted);
	}
	const Object *target = members.empty() ? nullptr : nearestOfType(center, actStr(a, 1));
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
	const Object *firstMember = members.front();
	const Coord3D from = *firstMember->getPosition();
	const Bool parity = opParityOn();
	std::vector<std::pair<Real, Object *>> buildings;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const ContainModuleInterface *contain = obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead() ? obj->getContain() : nullptr;
		if (!contain || !contain->isGarrisonable() || RA3WeaponStatuses::isOn(obj, "NOT_IN_WORLD"))
			continue;
		if (parity && (obj == firstMember || obj->getContainedBy()
			|| obj->testStatus(OBJECT_STATUS_SOLD) || RA3StructureUnpackUpdate::ra3UnderConstruction(obj)
			|| obj->isOffMap() != firstMember->isOffMap()))
			continue;
		const Relationship rel = (parity && team->getControllingPlayer())
			? team->getControllingPlayer()->getRelationship(obj->getTeam())
			: team->getRelationship(obj->getTeam());
		if (obj->getControllingPlayer() != team->getControllingPlayer() && (contain->getContainCount() != 0 || rel != NEUTRAL))
			continue;
		Real metric = 0.0f;
		if (parity)
		{
			// (0x57B3F0: Query_arg0 mode 3 = FROM_BOUNDINGSPHERE_3D)
			Coord3D d = *obj->getPosition();
			d.sub(from);
			metric = std::max(0.0f, d.length() - obj->getGeometryInfo().getBoundingSphereRadius());
		}
		else
		{
			const Real dx = obj->getPosition()->x - from.x, dy = obj->getPosition()->y - from.y;
			metric = dx * dx + dy * dy;
		}
		buildings.push_back(std::make_pair(metric, obj));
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
	const Coord3D center = middleOf(opParityOn() ? shownMembers(membersOf(team)) : membersOf(team));
	if (const Object *best = nearestOfType(center, actStr(a, 0), owner))
		setUnitReference(actStr(a, 2), best);
}

/// 0x591FA0 with the dead ones that are still there (0x844DF0: set 15)
void opOwnershipWithDeadToCounter(const RA3ScriptAction *a)
{
	if (!typeIsKnown(actStr(a, 0)))
		return;
	const std::vector<Player *> players = playersOf(a, 1);
	Int n = 0;
	if (opParityOn())
	{
		forEachInSet(players, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
		{
			if (!RA3StructureUnpackUpdate::ra3UnderConstruction(obj) && !RA3WeaponStatuses::isOn(obj, "CLONED")
				&& objectMatchesTypeOrList(obj, actStr(a, 0)))
				++n;
		});
	}
	else
	{
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (std::find(players.begin(), players.end(), obj->getControllingPlayer()) != players.end()
				&& !RA3StructureUnpackUpdate::ra3UnderConstruction(obj) && !RA3WeaponStatuses::isOn(obj, "CLONED") && objectMatchesTypeOrList(obj, actStr(a, 0)))
				++n;
	}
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

/// 0x584220
void opUnitAllowAutoAcquire(const RA3ScriptAction *a)
{
	if (const Object *u = resolveUnit(actStr(a, 0)))
		allowAutoAcquire(state().autoAcquireUnits, u->getID(), actBool(a, 1, TRUE));
}

/// 0x57B170
void opTeamAllowAutoAcquire(const RA3ScriptAction *a)
{
	for (const Object *m : membersOf(resolveTeam(actStr(a, 0))))
		allowAutoAcquire(state().autoAcquireUnits, m->getID(), actBool(a, 1, TRUE));
}

/// 0x5841B0 (his +265)
void opPlayerAllowAutoAcquire(const RA3ScriptAction *a)
{
	std::set<Int> &allowed = state().autoAcquirePlayers;
	const Bool on = actBool(a, 1, TRUE);
	for (const Player *p : playersOf(a, 0))
	{
		allowed.erase(p->getPlayerIndex());
		if (on)
			allowed.insert(p->getPlayerIndex());
	}
}

// ---- the camera

/// (0x559780) the cameras' times are thousandths of a second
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
	if (opParityOn())
		TheTacticalView->setCameraLockDrawable(nullptr);
	if (opParityOn() && camera && ms < 1)
	{
		// (0x5E5510: instant NamedCamera snap avoids W3DView::moveCameraTo 0->1ms clamp overwriting yaw on the next tick)
		TheTacticalView->lookAt(&camera->lookAt);
		TheTacticalView->setAngle(camera->yaw);
		TheTacticalView->zoomCamera(camera->zoom, 0, in, out);
		TheTacticalView->pitchCamera(camera->pitch, 0, in, out);
		return;
	}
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

/// 0x559780
void opMoveCamera(const RA3ScriptAction *a)
{
	moveCamera(actStr(a, 0), actReal(a, 1, 0.0f), actReal(a, 3, 0.0f), actReal(a, 4, 0.0f));
}

/// 0x582F20: the same for one player
void opPlayerMoveCamera(const RA3ScriptAction *a)
{
	const Player *watched = opParityOn() ? rts::getObservedOrLocalPlayer() : nullptr;
	for (const Player *p : playersOf(a, 0))
		if (opParityOn() ? (p == watched) : p->isLocalPlayer())
			moveCamera(actStr(a, 1), actReal(a, 2, 0.0f), actReal(a, 4, 0.0f), actReal(a, 5, 0.0f));
}

/// 0x559840: only with both waypoints; the zoom and the pitch are of the greatest and the default ones
void opSetupCamera(const RA3ScriptAction *a)
{
	const Waypoint *at = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 0)) : nullptr;
	const Waypoint *toward = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 3)) : nullptr;
	if (!at || !toward || !TheTacticalView)
		return;
	if (opParityOn())
	{
		TheTacticalView->stopDoingScriptedCamera();
		TheTacticalView->setCameraLock(INVALID_ID);
		TheTacticalView->setCameraLockDrawable(nullptr);
	}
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

std::string objectiveIdOf(const RA3ScriptAction *a, Int idx = 0)
{
	const AsciiString &s = actStr(a, idx);
	if (s.isNotEmpty())
		return s.str();
	if (Sage::tiberiumCampaignMissionsOn())
		return std::to_string(actInt(a, idx, 0));
	return std::string();
}

/// 0x592510, 0x559ED0, 0x56EE30, 0x592570
void linkObjective(const RA3ScriptAction *a, Bool waypoint, Bool withCategory)
{
	RA3Tutorial::MissionLink link;
	if (!linkOf(a, waypoint, link))
		return;
	const std::string objId = objectiveIdOf(a, 0);
	const Bool on = actBool(a, 2, !opParityOn());
	if (opParityOn())
	{
		// (0x4DFC60, 0x4EA670, 0x4EA720: stores per-link category without mutating Objective::category or creating ghost objectives)
		if (on && withCategory && actStr(a, 3).isNotEmpty())
			link.category = actStr(a, 3).str();
		RA3Tutorial::setObjectiveLink(objId.c_str(), link, on != FALSE);
		return;
	}
	if (on && withCategory && actStr(a, 3).isNotEmpty())
		RA3Tutorial::setObjectiveCategory(objId.c_str(), actStr(a, 3).str());
	RA3Tutorial::setObjectiveLink(objId.c_str(), link, on != FALSE);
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
		const Player *listener = opParityOn() ? rts::getObservedOrLocalPlayer() : (ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr);
		if (listener)
			sound.setPlayerIndex(listener->getPlayerIndex());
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

/// 0x59A7D0 (MOVIE_PLAY_RADAR): plays immediately in the radar box (or behind an active radar movie), independent of EVA speeches
void opMovie(const RA3ScriptAction *a)
{
	const AsciiString &name = actStr(a, 0);
	if (opParityOn())
	{
		if (name.isEmpty())
			return;
		if (!RA3Tutorial::state().radarMoviePlaying)
			RA3Tutorial::playRadarMovie(name.str());
		else
			queueSpeech(name, TRUE);
		return;
	}
	queueSpeech(name, TRUE);
}

/// 0x5563F0 (MOVIE_PLAY_FULLSCREEN)
void opMovieFullscreen(const RA3ScriptAction *a)
{
	const AsciiString &name = actStr(a, 0);
	if (!opParityOn())
	{
		queueSpeech(name, TRUE);
		return;
	}
	if (name.isEmpty())
		return;
	const bool fastMedia = getenv("RA3_TUTORIAL_FAST_AUDIO") && getenv("RA3_TUTORIAL_FAST_AUDIO")[0] == '1';
	if ((TheGlobalData && TheGlobalData->m_headless) || fastMedia || !TheInGameUI)
	{
		if (Sage::kwCampaignMissionsOn())
			RA3Tutorial::playRadarMovie(name.str());
		else
			RA3Tutorial::notifyMovieFinished(name.str());
		return;
	}
	TheInGameUI->playMovie(name);
	if (TheInGameUI->videoBuffer() == nullptr)
		RA3Tutorial::playRadarMovie(name.str());
	else
		RA3Tutorial::notifyMovieFinished(name.str());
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
	if (opParityOn())
	{
		// (0x58FDD0: 0x84F1C0 -> 0x84F0C0 shownMembers center, globally nearest across all matching players)
		const Coord3D middle = middleOf(shownMembers(membersOf(team)));
		const Object *best = nullptr;
		Real bestDist2 = 0.0f;
		for (const Player *owner : playersOf(a, 4))
			if (const Object *cand = nearestOfType(middle, actStr(a, 2), owner))
			{
				Coord3D d = *cand->getPosition();
				d.sub(middle);
				const Real d2 = d.lengthSqr();
				if (!best || d2 < bestDist2)
				{
					best = cand;
					bestDist2 = d2;
				}
			}
		if (best)
			firePowerAt(a, sp, *best->getPosition());
		return;
	}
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
	const Bool letOut = team && team->getControllingPlayer() && RA3Player::givenTeam(team->getControllingPlayer()) == team;		// (0x847DF0)
	std::vector<Object *> members = membersOf(team);
	for (Object *m : members)
		if (letOut && m->getContain())
			m->getContain()->removeAllContained(FALSE);
	if (letOut && opParityOn())
		members = membersOf(team);		// (0x847DF0: neutral garrison buildings that reverted to civilian team on evacuate are not destroyed)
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
	Team *team = resolveTeam(actStr(a, 0));
	const std::vector<Object *> members = commandableMembers(team);
	for (const Object *m : members)
		state().activeTeamAttacks.erase(m->getID());
	if (team != nullptr && wholeGroupStops())
	{
		stopTeam(team);
		return;
	}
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
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					ai->aiGuardArea(area, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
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
		AIUpdateInterface *ai = m->getAIUpdateInterface();
		if (!ai)
			continue;
		AICommandParms order(AICMD_GUARD_AREA, CMD_FROM_SCRIPT);
		order.m_polygon = area;
		order.m_intValue = GUARDMODE_NORMAL;
		if (wp)
			order.m_coords.push_back(*wp->getLocation());
		ai->aiDoCommand(&order);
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
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					ai->aiEnter(target, CMD_FROM_SCRIPT);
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
		if (m->getAIUpdateInterface() && contain->isValidContainerFor(m, FALSE) && !m->isKindOf(KINDOF_IMMOBILE) && !m->isDisabledByType(DISABLED_HELD))
			going.emplace_back(sqr(m->getPosition()->x - building->getPosition()->x) + sqr(m->getPosition()->y - building->getPosition()->y), m);
	std::stable_sort(going.begin(), going.end(), [](const std::pair<Real, Object *> &l, const std::pair<Real, Object *> &r) { return l.first < r.first; });
	for (const std::pair<Real, Object *> &m : going)
		m.second->getAIUpdateInterface()->aiEnter(building, CMD_FROM_PLAYER);
}

/// 0x5846E0, 0x721F70: what has an AI evacuates via AICMD_EVACUATE; what has none puts them out at once
void opExitBuilding(const RA3ScriptAction *a)
{
	Object *building = resolveUnit(actStr(a, 0));
	if (!building)
		return;
	if (opParityOn())
	{
		if (AIUpdateInterface *ai = building->getAIUpdateInterface())
		{
			ai->aiEvacuate(FALSE, CMD_FROM_SCRIPT);
			building->leaveGroup();
		}
		else if (ContainModuleInterface *contain = building->getContain())
			contain->removeAllContained(FALSE);
		return;
	}
	ContainModuleInterface *contain = building->getContain();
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

/** 0x57A270, 0x82CFC0: those that carry somebody let them out, a building too that has no AI; it is the script that says so.
	* GGC_RA3_SCRIPT_EXITALL_OLD=1: nothing, as before. GGC_RA3_EXITALL_BUILDINGS_OLD=1: not the buildings without an AI. GGC_RA3_EXITALL_SOURCE_OLD=1:
	* as if the player had */
void opTeamExitAll(const RA3ScriptAction *a)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCRIPT_EXITALL_OLD");
	if (!RA3GroupOrders::evacuatesOwn() || (old != nullptr && old[0] == '1'))
		return;
	const Bool ra3 = sage2ScriptsOn();
	std::vector<ObjectID> ids;
	for (const Object *m : commandableMembers(resolveTeam(actStr(a, 0)), ra3 && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_EXITALL_BUILDINGS_OLD"))))
		ids.push_back(m->getID());
	RA3GroupOrders::evacuate(ids, ra3 && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_EXITALL_SOURCE_OLD")) ? CMD_FROM_SCRIPT : CMD_FROM_PLAYER);
}

void orderUnitOrSquadExit(Object *unit)
{
	AIUpdateInterface *ai = unit ? unit->getAIUpdateInterface() : nullptr;
	if (!ai)
		return;
	if (objectMatchesKindOfName(unit, "HORDE"))
	{
		ai->aiExitInstantly(unit->getContainedBy(), CMD_FROM_SCRIPT);		// (0x4DDC60: command 57 for KINDOF_HORDE)
		if (RA3HordeContain *horde = RA3HordeContain::of(unit))
			for (const ObjectID mid : horde->getMemberIDs())
				if (Object *member = TheGameLogic->findObjectByID(mid))
					if (member->getContainedBy() && member->getAIUpdateInterface())
						member->getAIUpdateInterface()->aiExit(member->getContainedBy(), CMD_FROM_SCRIPT);
	}
	else
		ai->aiExit(unit->getContainedBy(), CMD_FROM_SCRIPT);
}

/// 0x57B580: each gets out of what it is in; its own passengers stay
void opTeamExitBuildings(const RA3ScriptAction *a)
{
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
	{
		if (opParityOn())
			orderUnitOrSquadExit(m);
		else if (m->getContainedBy() && m->getAIUpdateInterface())
			m->getAIUpdateInterface()->aiExit(nullptr, CMD_FROM_SCRIPT);
	}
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
		if (opParityOn() || !m->isEffectivelyDead())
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

/// 0x5834B0: each of a player's buildings (his set 10, by their numbers) that is alive. GGC_RA3_SCRIPT_SELL_OLD=1: every STRUCTURE of his on the map
void opSellEverything(const RA3ScriptAction *a)
{
	const Bool fromHisSet = sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_SELL_OLD"));
	for (const Player *p : playersOf(a, 0))
	{
		if (!fromHisSet)
		{
			std::vector<Object *> buildings;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->getControllingPlayer() == p && obj->isKindOf(KINDOF_STRUCTURE))
					buildings.push_back(obj);
			for (Object *building : buildings)
				sell(building);
			continue;
		}
		const std::set<ObjectID> his = RA3GlobalSettings1C::playerObjectSet(p->getPlayerIndex(), 10);
		for (const ObjectID id : his)
			sell(TheGameLogic->findObjectByID(id));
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
	const Player *watched = opParityOn() ? rts::getObservedOrLocalPlayer() : nullptr;
	for (const Player *p : playersOf(a, 0))
		if (opParityOn() ? (p == watched) : p->isLocalPlayer())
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
	if (opParityOn())
	{
		forEachInSet(owners, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
		{
			if (objectMatchesExactTypeOrList(obj, actStr(a, 1)))
				if (RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule(const_cast<Object *>(obj), power))
					module->setIgnoreRequirements(actBool(a, 3));
		});
		return;
	}
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (std::find(owners.begin(), owners.end(), obj->getControllingPlayer()) != owners.end() && objectMatchesTypeOrList(obj, actStr(a, 1)))
			if (RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule(obj, power))
				module->setIgnoreRequirements(actBool(a, 3));
}

/// 0x57D110, 0x4D5260: the rank goes up to where the points are, never down; the dying too (a3=0: no promotion VFX/SFX)
void opTeamExperience(const RA3ScriptAction *a)
{
	if (Team *team = resolveTeam(actStr(a, 0)))
	{
		if (opParityOn())
		{
			for (Object *m : membersOf(team))
				if (RA3ExperienceTracker *tracker = m ? RA3ObjectExtension::experienceTracker(m) : nullptr)
					tracker->setExperienceAndRaiseLevel(actInt(a, 1, 0), FALSE);
			return;
		}
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			if (RA3ExperienceTracker *tracker = it.cur() ? RA3ObjectExtension::experienceTracker(it.cur()) : nullptr)
				tracker->setExperienceAndRaiseLevel(actInt(a, 1, 0));
	}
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
			for (DLINK_ITERATOR<Team> team = proto->iterate_TeamInstanceList(); !team.done() && team.cur()->hasPlace(); team.advance())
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

/// (0x5B0F60, the audio's +100, 0x5958E0) a sound of the scripts is that player's; from now on it has been played for HAS_FINISHED_AUDIO
void play(AudioEventRTS &sound, const AsciiString &name, const Player *as)
{
	if (TheAudio != nullptr)
	{
		if (as != nullptr)
			sound.setPlayerIndex(as->getPlayerIndex());
		TheAudio->addAudioEvent(&sound);
	}
	notifyAudioPlayed(name);
}

/// 0x597400
void opPlaySound(const RA3ScriptAction *a)
{
	if (!playable(actStr(a, 0)))
		return;
	AudioEventRTS sound(actStr(a, 0));
	sound.setIsLogicalAudio(TRUE);
	play(sound, actStr(a, 0), opParityOn() ? rts::getObservedOrLocalPlayer() : ThePlayerList->getLocalPlayer());
}

/// 0x5974A0
void opPlaySoundAt(const RA3ScriptAction *a)
{
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	if (!wp || !playable(actStr(a, 0)))
		return;
	AudioEventRTS sound(actStr(a, 0), wp->getLocation());
	play(sound, actStr(a, 0), opParityOn() ? rts::getObservedOrLocalPlayer() : ThePlayerList->getLocalPlayer());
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
	if (opParityOn())
		RA3AudioSettings4::suspendDynamicMusic();		// (0x56E9D0: suspends dynamic music even when event name is empty)
	if (actStr(a, 0).isEmpty())
		return;
	if (!opParityOn())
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
	const Int seconds = actInt(a, 1, 0);
	if (std::any_of(members.begin(), members.end(), [](const Object *m) { return isThing(m) != FALSE; }))
		for (const Object *m : members)
		{
			if (!m->getDrawable())
				return;
			if (opParityOn() && seconds <= 0)
				state().scriptFlashes.erase(m->getID());		// (0x57B020: seconds <= 0 zeroes flash count immediately)
			else
				flash(m, seconds, color);
		}
}

void opTeamFlash(const RA3ScriptAction *a)
{
	flashTeam(a, nullptr);
}

/// 0x597CA0: flashes twice, then keeps its outline until another is set; a word there is not changes none
void opNamedOutline(const RA3ScriptAction *a)
{
	static const struct { const char *word; unsigned mark; } s_marks[] = {
		{ "NONE", 0u }, { "SELECTED", 0x40u }, { "HOVER_SELECT", 0x80u }, { "HOVER_ATTACK", 0xC0u }, { "UNKNOWN", 0x40u }
	};
	const Object *u = unitOrRemains(actStr(a, 0));
	if (!u || (opParityOn() && !u->getDrawable()))
		return;
	if (opParityOn())
	{
		// (0x597CA0, 0x401F20: exact uppercase match; unknown word leaves outline untouched but returns 3 != 0 so 2s flash still runs)
		for (const auto &m : s_marks)
			if (strcmp(actStr(a, 1).str(), m.word) == 0)
			{
				if (m.mark == 0)
					state().scriptOutlines.erase(u->getID());
				else
				{
					state().scriptOutlines[u->getID()] = m.mark;
					flash(u, 2, nullptr);
				}
				return;
			}
		flash(u, 2, nullptr);
		return;
	}
	for (const auto &m : s_marks)
	{
		if (strcmp(m.word, "UNKNOWN") == 0)
			continue;
		if (actStr(a, 1).compareNoCase(m.word) == 0)
		{
			if (m.mark == 0)
			{
				state().scriptOutlines.erase(u->getID());
				return;
			}
			state().scriptOutlines[u->getID()] = m.mark;
		}
	}
	flash(u, 2, nullptr);
}

/// 0x57B890, 0x57B790 (0xAAD150, 0xAAD1E0)
void showCounter(const RA3ScriptAction *a, Bool timer)
{
	const std::string cKey = timer ? timerKey(actStr(a, 0)) : variableKey(actStr(a, 0));
	const char *name = opParityOn() ? cKey.c_str() : actStr(a, 0).str();
	const char *label = actStr(a, 1).str();
	if (timer)
		RA3Tutorial::showCountdownTimer(name, label);
	else
		RA3Tutorial::showCounter(name, label);
	RA3Tutorial::showCounterRow(name, label, cKey, timer != FALSE);
}

/// 0x57B910, 0xAA89E0: both are kept under their names in one table
void opHideCounter(const RA3ScriptAction *a)
{
	const std::string scoped = variableKey(actStr(a, 0));
	const char *name = opParityOn() ? scoped.c_str() : actStr(a, 0).str();
	RA3Tutorial::hideCountdownTimer(name);
	RA3Tutorial::hideCounter(name);
	RA3Tutorial::hideCounterRow(name);
}

/// 0x576BD0, 0xB188F0: the original's kinds of event; there are none above 7
void radarEvent(const Coord3D &at, Int kind)
{
	if (!TheRadar || kind < 0 || kind > 7)
		return;
	const RadarEventType type = kind == 6 ? RADAR_EVENT_BEACON_PULSE : kind == 5 ? RADAR_EVENT_INFORMATION : mapRA3RadarEventType(kind);
	TheRadar->createEvent(&at, type);
}

/// 0x57B1E0, 0x576BD0
void opRadarEvent(const RA3ScriptAction *a)
{
	if (a->getNumParameters() < 1 || !a->getParameter(0))
		return;
	Coord3D at = {0.0f, 0.0f, 0.0f};
	a->getParameter(0)->getCoord3D(&at);
	radarEvent(at, actInt(a, 1, 0));
}

/// 0x58F6E0
void opObjectRadarEvent(const RA3ScriptAction *a)
{
	if (const Object *u = unitOrRemains(actStr(a, 0)))
		radarEvent(*u->getPosition(), actInt(a, 1, 0));
}

/// 0x592B30: of a unit there is (with a Drawable, symmetric with 0x592BC0 opRemoveInfoBox)
void opShowInfoBox(const RA3ScriptAction *a)
{
	const Object *u = opParityOn() ? unitOrRemains(actStr(a, 0)) : resolveUnit(actStr(a, 0));
	if (u && (!opParityOn() || u->getDrawable() != nullptr))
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

/// 0x584D80: from where its first member is (2D distance, exact template/list)
void opTeamAttackMoveTowards(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const std::vector<Object *> all = membersOf(team), members = commandableMembers(team);
	const Object *target = all.empty() ? nullptr : nearestOfType(*all.front()->getPosition(), actStr(a, 1), nullptr, FALSE);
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
	if (!u || (name.isEmpty() && !nameRefParityOn()))
		return;
	setUnitReference(name, u);
	if (!exactNames() && u->getName().isEmpty())
	{
		const char *slash = strchr(name.str(), '/');
		state().namesSeen.insert(toLowerStr(slash && slash[1] ? slash + 1 : name.str()));
	}
}

// ---- reinforcements

/// REINFORCE_PLACE: where 0x58D8E0 puts them. GGC_RA3_REINFORCE_PLACE_OLD=1: on the ground, under a bridge too, each looked for from its row's place
/// and keeping none
Bool reinforcePlaceOn()
{
	return sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_REINFORCE_PLACE_OLD"));
}

/// (the terrain's +28, 0x5C64C0) the height of the uppermost layer under a place: a bridge's deck, else the ground
Real heightUnder(const Coord3D &at)
{
	return reinforcePlaceOn() ? TheTerrainLogic->getLayerHeight(at.x, at.y, TheTerrainLogic->getHighestLayerForDestination(&at))
		: TheTerrainLogic->getGroundHeight(at.x, at.y);
}

/// what is made at a place, looking along the x axis (0x4D8420, 0x7E3170). asGiven: at that very height
Object *makeAt(const ThingTemplate *what, Team *team, const Coord3D &at, Bool asGiven = FALSE)
{
	Object *made = TheThingFactory->newObject(what, team);
	if (made == nullptr)
		return nullptr;
	Coord3D on = at;
	if (!asGiven)
		on.z = heightUnder(at);
	made->setPosition(&on);
	made->setOrientation(0.0f);
	return made;
}

/// (Object +0x120: its geometry's +16) how much room it takes, all round
Real roomOf(const Object *unit)
{
	const GeometryInfo &shape = unit->getGeometryInfo();
	return recheckedOn() ? shape.getBoundingCircleRadius() : shape.getMajorRadius();
}

/** 0x58D8E0, its second part: who is not of the transport's kind and not inside something yet gets into the transport; when one that may get in
	* finds it full, the next is made, beside the place they go to and not where they come in (0x58DCCA, 0x58E0B5). Then the transports go and let them out, and go off the map after that if the team says so;
	* who found no room goes too. (A team like that is not marked as made: 0x83CB60 is only for the others) */
void loadTransports(Team *team, Object *transport, const Coord3D &from, const Coord3D &to, Bool leave)
{
	const ThingTemplate *kind = transport->getTemplate();
	Int made = 1;
	for (Object *unit : membersOf(team))
	{
		ContainModuleInterface *room = transport->getContain();
		if (room == nullptr)
			break;
		if (unit->getTemplate()->isEquivalentTo(kind) || unit->getContainedBy() != nullptr || !room->isValidContainerFor(unit, FALSE))
			continue;
		if (!room->isValidContainerFor(unit, TRUE))
		{
			Coord3D beside = recheckedOn() ? to : from;
			if (reinforcePlaceOn())
				beside.z = heightUnder(beside);		// (0x58E0B5: the height at the place itself)
			beside.x += static_cast<Real>(made) * roomOf(transport);
			Object *next = makeAt(kind, team, beside, reinforcePlaceOn());
			if (next == nullptr || next->getContain() == nullptr)
				break;
			notifyObjectReady(next);
			++made;
			transport = next;
			room = next->getContain();
		}
		room->addToContain(unit);
	}
	for (Object *unit : membersOf(team))
	{
		AIUpdateInterface *ai = unit->getAIUpdateInterface();
		if (ai == nullptr)
			continue;
		if (!unit->getTemplate()->isEquivalentTo(kind))
		{
			if (!unit->isDisabledByType(DISABLED_HELD))
				ai->aiMoveToPosition(&to, CMD_FROM_SCRIPT);
		}
		else if (leave)
			ai->aiMoveToAndEvacuateAndExit(&to, CMD_FROM_SCRIPT);		// (0x572070)
		else
			ai->aiMoveToAndEvacuate(&to, CMD_FROM_SCRIPT);		// (0x571FE0)
	}
}

/** 0x58D8E0, 0x614450, 0x619F10: who gets into which transport of a team that starts full: those that take most room first, each into the first of
	* the transports, the largest first, that has so much left; who finds none stays out. One that takes no room at all (0x6DD100) fits nowhere */
void fillTeamsTransports(Team *team, const Object *notThis)
{
	struct Room { Object *unit; Int size; };
	std::vector<Room> transports, others;
	for (Object *unit : membersOf(team))
	{
		if (unit == notThis)
			continue;
		const ContainModuleInterface *contain = unit->getContain();
		if (!unit->isKindOf(KINDOF_TRANSPORT))
			others.push_back({ unit, unit->getTransportSlotCount() != 0 ? unit->getTransportSlotCount() : 0x7FFFFF });
		else if (contain != nullptr)
			transports.push_back({ unit, contain->getContainMax() });
	}
	const auto larger = [](const Room &l, const Room &r) { return l.size > r.size; };
	std::stable_sort(transports.begin(), transports.end(), larger);
	std::stable_sort(others.begin(), others.end(), larger);
	for (const Room &one : others)
	{
		const auto into = std::find_if(transports.begin(), transports.end(), [&one](const Room &room) { return room.size >= one.size; });
		if (into == transports.end())
			continue;
		into->size -= one.size;
		into->unit->getContain()->addToContain(one.unit);
	}
}

/** 0x58D8E0: one more of a map's team, at the place or at the waypoint the team comes in at: its units in rows along the x axis, a row for each
	* entry, 2 1/4 of its radius apart, the next row two radii of the last one behind it. Round a building each at the nearest place it may stand
	* (0x691120), which it keeps for itself (0x6DD230); the next one's is looked for beside the one just found. No price is noted: they were not
	* bought (GGC_RA3_REINFORCE_PRICE_OLD=1: it is, as before). Each gets its entry's upgrades (0x790A20) and rank (0x75D670). If it came in elsewhere it goes to the place as a team (0x833E80) */
void createReinforcements(const AsciiString &teamName, const Coord3D &place, Bool atBuilding)
{
	const TeamPrototype *proto = resolveTeamPrototype(teamName);
	const TeamTemplateInfo *entries = proto != nullptr ? proto->getTemplateInfo() : nullptr;
	if (entries == nullptr)
		return;
	Coord3D from = place;
	if (entries->m_startReinforceWaypoint.isNotEmpty())
		if (const Waypoint *in = TheTerrainLogic->getWaypointByName(entries->m_startReinforceWaypoint))
			from = *in->getLocation();
	const Bool elsewhere = from.x != place.x || from.y != place.y;
	Team *team = TheTeamFactory->createInactiveTeam(proto->getName());		// (0x84F7F0)
	if (team == nullptr)
		return;
	MapScriptState &st = state();
	st.createdTeamProtos.insert(proto);
	st.populatedTeams.insert(team);

	const ThingTemplate *carrier = entries->m_transportUnitType.isNotEmpty() ? resolveThingTemplate(entries->m_transportUnitType.str()) : nullptr;
	Object *transport = carrier != nullptr ? makeAt(carrier, team, from, reinforcePlaceOn()) : nullptr;
	if (transport != nullptr)
		notifyObjectReady(transport);
	Real row = from.y;
	for (Int i = 0; i < entries->m_numUnitsInfo; ++i)
	{
		const ThingTemplate *kind = resolveThingTemplate(entries->m_unitsInfo[i].unitThingName.str());
		const Object *last = nullptr;
		Coord3D found = { from.x, row, from.z };
		for (Int k = 0; kind != nullptr && k < entries->m_unitsInfo[i].maxUnits; ++k)
		{
			Object *unit = TheThingFactory->newObject(kind, team);
			if (unit == nullptr)
				continue;
			if (RA3ObjectExtension::purchasePriceOn() && unit->getControllingPlayer() &&
				!(sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_REINFORCE_PRICE_OLD"))))
				RA3ObjectExtension::setPurchasePrice(unit, static_cast<Real>(kind->calcCostToBuild(unit->getControllingPlayer())));
			Coord3D at = { from.x + 2.25f * static_cast<Real>(k) * roomOf(unit), row, from.z };
			if (reinforcePlaceOn())
			{
				at.y = found.y;
				at.z = found.z;
			}
			if (atBuilding && !elsewhere && unit->getAIUpdateInterface() != nullptr && RA3Pathfinder::get() != nullptr)
			{
				RA3Pathfinder::get()->adjustGoalNearestRA3(unit, unit->getAIUpdateInterface()->getPathfindLocoProps(), &at, FALSE);
				if (reinforcePlaceOn())
					RA3Pathfinder::get()->updateGoal(unit, &at, TheTerrainLogic->getLayerForDestination(&at));
			}
			at.z = heightUnder(at);
			found = at;
			unit->setPosition(&at);
			unit->setOrientation(0.0f);
			notifyObjectReady(unit);
			equipReinforcement(unit, proto->getName(), i);
			last = unit;
		}
		if (last != nullptr)
			row = (reinforcePlaceOn() ? found.y : row) + 2.0f * roomOf(last);
	}
	if (entries->m_teamStartsFull)
		fillTeamsTransports(team, transport);
	if (transport != nullptr)
	{
		loadTransports(team, transport, from, place, entries->m_transportsExit);
		return;
	}
	team->setActive();
	if (!elsewhere)
		return;
	const std::vector<Object *> members = commandableMembers(team);
	if (RA3GroupOrders::teamsOwn())
	{
		if (TeamOrder group{members})
			RA3GroupOrders::send(members, place, FALSE, CMD_FROM_SCRIPT);
	}
	else		// GGC_RA3_TEAMMOVE_OLD=1: each to the very place
		for (Object *unit : members)
			if (AIUpdateInterface *ai = unit->getAIUpdateInterface())
				ai->aiMoveToPosition(&place, CMD_FROM_SCRIPT);
}

/// 5A2B40's two cases of it: at a waypoint; where a unit is. GGC_RA3_SCRIPT_REINFORCE_OLD=1: as before 12-25 (nobody gets into the transport)
void opReinforce(const RA3ScriptAction *a, Bool atUnit)
{
	if (!sage2ScriptsOn() || !scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_REINFORCE_OLD")))
	{
		executeOldAction(a, nullptr);
		return;
	}
	if (atUnit)
	{
		if (const Object *unit = resolveUnit(actStr(a, 1)))
			createReinforcements(actStr(a, 0), *unit->getPosition(), unit->isKindOf(KINDOF_STRUCTURE));
	}
	else if (const Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
		createReinforcements(actStr(a, 0), *wp->getLocation(), FALSE);
}

// ---- a computer player's settings

/// 0x583D00, 0x8BDB50: the enemy's place in the computer's table: 0 or less is none, and the creeps (0x88FDE0) have none
void opEnemyPriority(const RA3ScriptAction *a)
{
	const Player *enemy = resolvePlayer(actStr(a, 1));
	RA3AIPlayer *computer = RA3AIPlayer::of(resolvePlayer(actStr(a, 0)));
	if (computer != nullptr && enemy != nullptr)
		computer->setEnemyPriority(enemy->getPlayerIndex(), std::max(0, actInt(a, 2, 0)));
}

/// 0x583C80: he alone, with 10
void opFavoredEnemy(const RA3ScriptAction *a)
{
	const Player *enemy = resolvePlayer(actStr(a, 1));
	RA3AIPlayer *computer = RA3AIPlayer::of(resolvePlayer(actStr(a, 0)));
	if (computer != nullptr && enemy != nullptr)
		computer->setFavoredEnemy(enemy->getPlayerIndex());
}

/// 0x584250, 0x8B5770
void opMakeBase(const RA3ScriptAction *a)
{
	Player *p = resolvePlayer(actStr(a, 0));
	const Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1));
	if (p != nullptr)
		state().aiMakeBasePlayers.insert(p->getPlayerIndex());		// (the older co-operation's only)
	RA3AIPlayer *computer = RA3AIPlayer::of(p);
	if (computer != nullptr && wp != nullptr)
		computer->makeBaseAt(*wp->getLocation());
}

/// 0x584170, 0x880E80 (its +1672); 0x5840F0, 0x8C3570: only a change is one
void opComputerUses(const RA3ScriptAction *a, Bool rebuilding)
{
	RA3AIPlayer *computer = RA3AIPlayer::of(resolvePlayer(actStr(a, 0)));
	if (computer == nullptr)
		return;
	if (rebuilding)
		computer->setUseRebuildSystem(actBool(a, 1, TRUE));
	else
		computer->setUseRepairs(actBool(a, 1, TRUE));
}

/// 0x585E80: an upgrade on, or off, the player's list of those he cannot have (0x845AA0, 0x841FF0)
void opAllowUpgrade(const RA3ScriptAction *a)
{
	const std::string upgrade = RA3Tutorial::normalizeName(actStr(a, 1).str());
	if (upgrade.empty())
		return;
	for (const Player *p : playersOf(a, 0))
	{
		auto &cannot = state().disallowedUpgrades[p->getPlayerIndex()];
		if (actBool(a, 2))
			cannot.erase(upgrade);
		else
			cannot.insert(upgrade);
	}
}

/// 0x585C40, 0x846910: the bonus of his red alert goes, and there is none any more (its +30: RA3RedAlertManager asks threatBonusDisabled)
void opNoRedAlertBonus(const RA3ScriptAction *a)
{
	for (const Player *p : playersOf(a, 0))
		state().threatBonusDisabledPlayers.insert(p->getPlayerIndex());
}

// ---- who kills whom

/// (0x59AB90, 0x592830) what a script asks to be counted: the types, and whose they are: each of the players the names mean
KillRecordRule killRuleOf(const RA3ScriptAction *a, Bool &known)
{
	const Player *killer = resolvePlayer(actStr(a, 1)), *victim = resolvePlayer(actStr(a, 3));
	KillRecordRule rule;
	rule.killerTemplateNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
	rule.victimTemplateNorm = RA3Tutorial::normalizeName(actStr(a, 2).str());
	rule.killerPlayerIndex = killer != nullptr ? killer->getPlayerIndex() : -1;
	rule.victimPlayerIndex = victim != nullptr ? victim->getPlayerIndex() : -1;
	for (const Player *p : playersOf(a, 1))
		rule.killers |= p->getPlayerMask();
	for (const Player *p : playersOf(a, 3))
		rule.victims |= p->getPlayerMask();
	known = severalKillPlayers() ? rule.killers != 0 && rule.victims != 0 : killer != nullptr && victim != nullptr;
	return rule;
}

const KillRecordRule *sameKillRule(const KillRecordRule &rule)
{
	if (severalKillPlayers())
	{
		for (const KillRecordRule &has : state().killRules)
			if (has.meets(rule))
				return &has;
		return nullptr;
	}
	for (const KillRecordRule &has : state().killRules)
		if (has.killerPlayerIndex == rule.killerPlayerIndex && has.victimPlayerIndex == rule.victimPlayerIndex
			&& has.killerTemplateNorm == rule.killerTemplateNorm && has.victimTemplateNorm == rule.victimTemplateNorm)
			return &has;
	return nullptr;
}

/// 0x59AB90, 0x596040: counted from now on (0x5991C0). Even a 0-mask rule is inserted with count = 0 so STORE_OBJECT_KILL_COUNT_TO_COUNTER yields 0
void opCountKills(const RA3ScriptAction *a)
{
	Bool known = FALSE;
	const KillRecordRule rule = killRuleOf(a, known);
	if ((known || !whoOn() || opParityOn()) && sameKillRule(rule) == nullptr)
		state().killRules.push_back(rule);
}

/// 0x592830: how many up to now; -1 when nobody asked for them to be counted
void opKillsToCounter(const RA3ScriptAction *a)
{
	Bool known = FALSE;
	const KillRecordRule *rule = sameKillRule(killRuleOf(a, known));
	state().counters[variableKey(actStr(a, 4))].value = rule != nullptr ? rule->count : -1;
}

// ---- the map

/// 0x584410, 0x992110 (0x991260): every cell seen by the players from now on; 0x992DD0 (0x992CE0): no longer. If there is no such player: by every human
void opRevealAll(const RA3ScriptAction *a, Bool on)
{
	std::vector<Player *> players = playersOf(a, 0);
	if (players.empty() && recheckedOn())
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (ThePlayerList->getNthPlayer(i)->getPlayerType() == PLAYER_HUMAN)
				players.push_back(ThePlayerList->getNthPlayer(i));
	for (const Player *p : players)
		if (on)
			ThePartitionManager->revealMapForPlayerPermanently(p->getPlayerIndex());
		else
			ThePartitionManager->undoRevealMapForPlayerPermanently(p->getPlayerIndex());
}

/// 0x591550, 0x57FFE0, 0x58BB00: what was revealed under that name is not any more: round a waypoint (0x992A90) or in an area (0x992B20)
void opUndoReveal(const RA3ScriptAction *a)
{
	std::map<std::string, NamedShroudReveal> &all = state().namedReveals;
	auto it = opParityOn() ? all.find(actStr(a, 0).str()) : all.end();
	if (it == all.end())
		it = all.find(toLowerStr(actStr(a, 0).str()));
	if (it == all.end())
		return;
	NamedShroudReveal reveal = it->second;
	all.erase(it);
	if (opParityOn())
	{
		// (0x57FFE0: re-resolve player token and area/waypoint in current caller scope at undo time)
		if (reveal.playerToken.isNotEmpty())
			reveal.playerMask = maskOfPlayerToken(reveal.playerToken);
		if (reveal.playerMask == 0)
			return;
		if (reveal.area.isNotEmpty())
			lookAtArea(reveal, FALSE);
		else if (const Waypoint *wp = reveal.waypointName.isNotEmpty() && TheTerrainLogic ? TheTerrainLogic->getWaypointByName(reveal.waypointName) : nullptr)
			ThePartitionManager->undoShroudReveal(wp->getLocation()->x, wp->getLocation()->y, reveal.radius, reveal.playerMask);
		else if (reveal.waypointName.isEmpty())
			ThePartitionManager->undoShroudReveal(reveal.x, reveal.y, reveal.radius, reveal.playerMask);
		return;
	}
	if (reveal.area.isNotEmpty())
		lookAtArea(reveal, FALSE);
	else
		ThePartitionManager->undoShroudReveal(reveal.x, reveal.y, reveal.radius, reveal.playerMask);
}

/// 0x59AB00, 0x68CAB0, 0x599100: the paths of the people who play do not go there; which areas are so is kept by their names
void opCloseArea(const RA3ScriptAction *a)
{
	const AsciiString &name = actStr(a, 0);
	if (resolveTriggerArea(name) == nullptr)
		return;
	const Bool closed = actBool(a, 1);
	closeAreaToHumans(name, closed);
	if (closed)
		state().activeImpassableAreas.insert(name.str());
	else
		state().activeImpassableAreas.erase(name.str());
}

/// 0x58D4D0: each of the team that has an AI, command 69: attacking on its way to where the unit is now (76EE90)
void opTeamAttackMoveToNamed(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const Object *target = resolveUnit(actStr(a, 1));
	if (team == nullptr || target == nullptr)
		return;
	const Coord3D to = *target->getPosition();
	for (Object *unit : membersOf(team))
		if (AIUpdateInterface *ai = unit->getAIUpdateInterface())
			ai->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

// ---- the mission's list, the interface and the camera

/// 0x559FA0 (one of its four states), 0x559F30, 0x4DFC60, 0x4DFB30: what is said and shown only after the first 3 frames
void opObjective(const RA3ScriptAction *a, Int status)
{
	if (status >= 0 && status <= 3)
		RA3Tutorial::setObjectiveStatus(objectiveIdOf(a, 0).c_str(), static_cast<RA3Tutorial::ObjectiveStatus>(status), TheGameLogic->getFrame() > 3);
}

/** 0x57B670, 0x57B6B0: the interface is told (0x577700 with the radar or without, 0x577760), and what stands behind a building is not drawn
	* through it meanwhile; afterwards it is, whatever it was before (the display's +312). GGC_RA3_SCRIPT_VIEW_OLD=1: it stays as it is */
void opLetterbox(Bool on, Bool withRadar)
{
	RA3Tutorial::setLetterbox(on, withRadar);
	if (sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_VIEW_OLD")))
		TheGameLogic->setShowBehindBuildingMarkers(!on);
}

/// 0x573480: to a waypoint; a camera of that name is not asked for. (0x5ECF00) GGC_RA3_SCRIPT_VIEW_OLD=1: a camera first
void opResetCamera(const RA3ScriptAction *a)
{
	if (!sage2ScriptsOn() || !scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_VIEW_OLD")))
	{
		executeOldAction(a, nullptr);
		return;
	}
	const Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 0));
	if (wp != nullptr && TheTacticalView != nullptr)
	{
		if (cameraTells())
			forgetCameraWay();
		resetCameraTo(wp->getLocation(), nullptr, a);
	}
}

/// 0x57DE40: nothing is selected any more. (The original sends message 504 for it, and the logic hears of it a little later; here at once)
void opDeselect(const RA3ScriptAction *a)
{
	Player *local = ThePlayerList->getLocalPlayer();
	if (!RA3GroupOrders::withoutGroups() || !RA3Player::of(local))
	{
		executeOldAction(a, nullptr);
		return;
	}
	const ScriptSelects free(state().selectionLocked);
	if (TheInGameUI)
		TheInGameUI->deselectAllDrawables();
	RA3Player::of(local)->selectOnly(nullptr);
	if (TheNetwork == nullptr || !recheckedOn())
		return;
	// (0x60C440) the message goes out from every machine for who sits there: all of them have nothing selected then, and every machine knows it
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p != nullptr && p->getPlayerType() == PLAYER_HUMAN && RA3Player::of(p) != nullptr)
			RA3Player::of(p)->selectOnly(nullptr);
	}
}

// ---- a unit told what to do by its name

/// GGC_RA3_SCRIPT_NAMED_ORDER_OLD=1: a unit told to go stays in its group, and the details that came with it (12-25)
Bool namedOrdersOn() { return sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_NAMED_ORDER_OLD")); }

/// one that is there and can be told something, with where it is told to go
struct NamedOrder
{
	Object *unit;
	AIUpdateInterface *ai;
	const Waypoint *to;

	explicit NamedOrder(const RA3ScriptAction *a, Int waypoint = -1)
		: unit(resolveUnit(actStr(a, 0))), ai(unit != nullptr ? unit->getAIUpdateInterface() : nullptr),
			to(waypoint >= 0 ? TheTerrainLogic->getWaypointByName(actStr(a, waypoint)) : nullptr) { }
};

/// 0x58D620: out of its group, the rest of its way forgotten, command 0. (Its other half, command 78 for what 0x7A8B80 says, never comes: it says no)
void opMoveNamed(const RA3ScriptAction *a)
{
	const NamedOrder order(a, 1);
	if (order.ai == nullptr || order.to == nullptr)
		return;
	if (namedOrdersOn())
		leaveForOwnOrder(order.unit, TRUE);
	applyReverseMoveIfArmed(order.unit);
	order.ai->aiMoveToPosition(order.to->getLocation(), CMD_FROM_SCRIPT);
}

/// 0x58D700: the same with command 15
void opAttackMoveNamed(const RA3ScriptAction *a)
{
	const NamedOrder order(a, 1);
	if (order.ai == nullptr || order.to == nullptr)
		return;
	leaveForOwnOrder(order.unit, TRUE);
	order.ai->aiAttackMoveToPosition(order.to->getLocation(), NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// 0x590CA0
void opStopNamed(const RA3ScriptAction *a)
{
	const NamedOrder order(a);
	if (order.ai != nullptr)
		order.ai->aiIdle(CMD_FROM_SCRIPT);
}

/// 0x58E560 (command 11, out of its group), 0x592BF0 (command 12, stays in it)
void opNamedAttackNamed(const RA3ScriptAction *a, Bool forced)
{
	const NamedOrder order(a);
	Object *target = resolveUnit(actStr(a, 1));
	if (order.ai == nullptr || target == nullptr)
		return;
	if (forced)
	{
		order.ai->aiForceAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		return;
	}
	leaveForOwnOrder(order.unit, FALSE);
	order.ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// 0x592C40: command 14, at the waypoint's 3D position
void opNamedAttackWaypoint(const RA3ScriptAction *a)
{
	const NamedOrder order(a, 1);
	if (order.ai == nullptr || order.to == nullptr)
		return;
	Coord3D at = *order.to->getLocation();
	if (!opParityOn())
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
	order.ai->aiAttackPosition(&at, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

/// 0x58E600: command 34
void opNamedAttackArea(const RA3ScriptAction *a)
{
	const NamedOrder order(a);
	const PolygonTrigger *area = resolveTriggerArea(actStr(a, 1));
	if (order.ai == nullptr || area == nullptr)
		return;
	leaveForOwnOrder(order.unit, FALSE);
	order.ai->aiAttackArea(area, CMD_FROM_SCRIPT);
}

/** 0x58ECD0 (command 6; without the name of a waypoint to begin at: that one is opFollowWaypointsStartingAt), 0x58EE00 (command 7, exactly along
	* it): from the nearest waypoint (2D, 0x861C80) that has the path's label as any of its three, case or not */
void opNamedFollowPath(const RA3ScriptAction *a, Bool exactly)
{
	const NamedOrder order(a);
	const AsciiString &label = actStr(a, 1);
	if (order.ai == nullptr || label.isEmpty())
		return;
	Waypoint *from = TheTerrainLogic->getClosestWaypointOnPath(order.unit->getPosition(), label);
	if (from == nullptr)
		return;
	if (namedOrdersOn())
		leaveForOwnOrder(order.unit, FALSE);
	applyReverseMoveIfArmed(order.unit);
	if (exactly)
		order.ai->aiFollowWaypointPathExact(from, CMD_FROM_SCRIPT);
	else
		order.ai->aiFollowWaypointPath(from, CMD_FROM_SCRIPT);
}

/// 0x58FB70: command 25, without saying out of what: he leaves through its exit in the frames that follow (755E20, root state 38).
/// GGC_RA3_SCRIPT_EXIT_OLD=1: he is out at once
void opNamedExit(const RA3ScriptAction *a)
{
	if (!sage2ScriptsOn() || !scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_EXIT_OLD")))
	{
		executeOldAction(a, nullptr);
		return;
	}
	const NamedOrder order(a);
	if (opParityOn())
	{
		orderUnitOrSquadExit(order.unit);		// (0x58FB70: command 57 for KINDOF_HORDE, command 25 otherwise)
		return;
	}
	if (order.ai != nullptr && order.unit->getContainedBy() != nullptr)
		order.ai->aiExit(order.unit->getContainedBy(), CMD_FROM_SCRIPT);
}

/// 0x590DE0: it stops, and its sequential script rests: frames, or whole seconds
void opNamedIdle(const RA3ScriptAction *a, Bool seconds)
{
	const NamedOrder order(a);
	if (order.ai == nullptr)
		return;
	order.ai->aiIdle(CMD_FROM_SCRIPT);
	SequentialScript target;
	target.objectID = order.unit->getID();
	setSequenceTimer(target, seconds ? actInt(a, 1, 0) * LOGICFRAMES_PER_SECOND : actInt(a, 1, 0));
}

/// 0x57BC30: the same for a team, which stops as a group does (0x82C830). Also what TEAM_GUARD_FOR_SECONDS is: nobody guards anything
void opTeamIdleFor(const RA3ScriptAction *a, Bool seconds)
{
	Team *team = resolveTeam(actStr(a, 0));
	if (team == nullptr)
		return;
	if (namedOrdersOn())
		teamIdle(a);
	else
		idleTeam(team);
	SequentialScript target;
	target.teamID = team->getID();
	setSequenceTimer(target, seconds ? actInt(a, 1, 0) * LOGICFRAMES_PER_SECOND : actInt(a, 1, 0));
}

void opTeamGuardFor(const RA3ScriptAction *a)
{
	if (namedOrdersOn())
		opTeamIdleFor(a, TRUE);
	else
		teamIdle(a);
}

// ---- what is done to a unit, or to each of a team

/// 0x58F380, 0x79EA50: as much damage as it can have at most, of the kind nothing is proof against; one that is indestructible dies of it too
void opKillNamed(const RA3ScriptAction *a)
{
	Object *unit = resolveUnit(actStr(a, 0));
	if (unit == nullptr)
		return;
	if (BodyModuleInterface *body = unit->getBodyModule())
		body->setIndestructible(FALSE);
	unit->kill();
}

/// 0x58F100, 0x79EA10: so many whole points of that kind, from nobody
void opDamageNamed(const RA3ScriptAction *a)
{
	Object *unit = resolveUnit(actStr(a, 0));
	if (unit == nullptr)
		return;
	DamageInfo hit;
	hit.in.m_sourceID = INVALID_ID;
	hit.in.m_damageType = DAMAGE_UNRESISTABLE;
	hit.in.m_deathType = DEATH_NORMAL;
	hit.in.m_amount = static_cast<Real>(std::max(0, actInt(a, 1, 0)));
	unit->attemptDamage(&hit);
}

/// 0x592600, 0x57DFC0
void opChangeStatus(const RA3ScriptAction *a, Bool ofTeam)
{
	Object *single = ofTeam ? nullptr : (statusModelCondParityOn() ? unitOrRemains(actStr(a, 0)) : resolveUnit(actStr(a, 0)));
	for (Object *unit : ofTeam ? membersOf(resolveTeam(actStr(a, 0))) : std::vector<Object *>(1, single))
		applyStatusChangeToObject(unit, actStr(a, 1), actBool(a, 2));
}

/// 0x591640, 0x57D200
void opPanelFlag(const RA3ScriptAction *a, Bool ofTeam)
{
	Object *single = ofTeam ? nullptr : (statusModelCondParityOn() ? unitOrRemains(actStr(a, 0)) : resolveUnit(actStr(a, 0)));
	for (Object *unit : ofTeam ? membersOf(resolveTeam(actStr(a, 0))) : std::vector<Object *>(1, single))
		applyPanelFlagToSingleObject(unit, actStr(a, 1), actBool(a, 2));
}

/// 0x591000: for so many whole seconds, or, without a time, from now on
void opShowCondition(const RA3ScriptAction *a)
{
	Object *u = statusModelCondParityOn() ? unitOrRemains(actStr(a, 0)) : resolveUnit(actStr(a, 0));
	applyModelConditionToObject(u, actStr(a, 1), actReal(a, 2, 0.0f), TRUE);
}

/// 0x590EE0, 0x57BD80, 0x75CE70, 0x7454D0
void opShowConditionFor(const RA3ScriptAction *a, Bool ofTeam)
{
	if (statusModelCondParityOn())
	{
		const Int wholeSec = static_cast<Int>(actReal(a, 2, 0.0f));
		const Int frames = wholeSec * LOGICFRAMES_PER_SECOND;
		if (ofTeam)
		{
			// (0x57BD80 -> 0x7454D0: team variant always goes through timed wake; < 1s -> 0 frames expires immediately, never permanent)
			for (Object *unit : membersOf(resolveTeam(actStr(a, 0))))
				applyTimedModelConditionFrames(unit, actStr(a, 1), frames);
		}
		else
		{
			// (0x590EE0 -> 0x75CE70: unit variant sets permanent only when frames == 0; <= -1s goes through timed wake)
			Object *u = unitOrRemains(actStr(a, 0));
			if (frames == 0)
				applyModelConditionToObject(u, actStr(a, 1), 0.0f, TRUE);
			else
				applyTimedModelConditionFrames(u, actStr(a, 1), frames);
		}
		return;
	}
	const Real time = namedOrdersOn() ? std::floor(std::max(0.0f, actReal(a, 2, 0.0f))) : actReal(a, 2, 1.0f);
	for (Object *unit : ofTeam ? membersOf(resolveTeam(actStr(a, 0))) : std::vector<Object *>(1, resolveUnit(actStr(a, 0))))
		applyModelConditionToObject(unit, actStr(a, 1), time, TRUE);
}

/// 0x5913A0, 0x779650; 0x5913F0, 0x75D4B0: the upgrade comes first (ignores KINDOF_HORDE shells)
void opNamedUpgrade(const RA3ScriptAction *a, Bool give)
{
	const RA3UpgradeTemplate *upgrade = resolveUpgradeTemplate(actStr(a, 0).str());
	Object *unit = opParityOn() ? unitOrRemains(actStr(a, 1)) : resolveUnit(actStr(a, 1));
	if (upgrade == nullptr || unit == nullptr || (opParityOn() && objectMatchesKindOfName(unit, "HORDE")))
		return;
	if (give)
		RA3ObjectExtension::giveUpgrade(unit, upgrade);
	else
		RA3ObjectExtension::removeUpgrade(unit, upgrade);
}

/// 0x57D3C0, 0x83CAE0: distributes upgrades through HordeContain to squad members and includes dying members
void opTeamUpgrade(const RA3ScriptAction *a)
{
	const RA3UpgradeTemplate *upgrade = resolveUpgradeTemplate(actStr(a, 1).str());
	if (!upgrade)
		return;
	for (Object *unit : membersOf(resolveTeam(actStr(a, 0))))
	{
		if (!unit || (!opParityOn() && unit->isEffectivelyDead()))
			continue;
		if (opParityOn())
		{
			if (RA3HordeContain *horde = RA3HordeContain::of(unit))
			{
				for (const ObjectID mid : horde->getMemberIDs())
					if (Object *member = TheGameLogic->findObjectByID(mid))
						RA3ObjectExtension::giveUpgrade(member, upgrade);
				continue;
			}
		}
		RA3ObjectExtension::giveUpgrade(unit, upgrade);
	}
}

/// 0x58FCD0: ready in so many seconds from now
void opPowerCountdown(const RA3ScriptAction *a)
{
	const Object *unit = resolveUnit(actStr(a, 0));
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
	RA3SpecialPowerModule *power = unit != nullptr && sp != nullptr ? RA3ObjectExtension::specialPowerModule(unit, sp) : nullptr;
	if (power != nullptr)
		power->setReadyFrame(TheGameLogic->getFrame() + static_cast<UnsignedInt>(std::max(0, actInt(a, 2, 0)) * LOGICFRAMES_PER_SECOND));
}

// ---- players

/// 0x585000, 0x851140: a tech on the player's list of those he cannot have, or off it
void opLockTech(const RA3ScriptAction *a)
{
	const RA3PlayerTech *tech = resolvePlayerTech(actStr(a, 1).str());
	if (tech == nullptr)
		return;
	for (Player *p : playersOf(a, 0))
		if (auto *techs = RA3Player::techManagerOf(p))
			techs->setTechDisabled(tech, actBool(a, 2));
}

/// 0x585F30 (his +244)
void opShareIncome(const RA3ScriptAction *a)
{
	for (Player *p : playersOf(a, 0))
		RA3Player::of(p)->setRA3ShareResources(actBool(a, 1));
}

/// 0x5839C0, 0x84D240: what the second is to the first, not the other way round
void opPlayerRelation(const RA3ScriptAction *a)
{
	Player *who = resolvePlayer(actStr(a, 0));
	Player *to = resolvePlayer(actStr(a, 1));
	if (who == nullptr || to == nullptr || a->getNumParameters() <= 2)
		return;
	const Relationship was = who->getRelationship(to->getDefaultTeam()), now = parseScriptRelation(a->getParameter(2));
	who->setPlayerRelationship(to, now);
	RA3AIPlayer *computer = RA3AI::enemyJoinOn() && was != now && (was == ENEMIES || now == ENEMIES) ? RA3AIPlayer::of(who) : nullptr;
	if (computer != nullptr)		// (0x84D240: only what is new to him, and only of enemies)
		computer->ra3RelationChanged(to, now == ENEMIES);
}

/// 0x585BD0, 0x84C6D0: his power before any building makes some, never less than none; only what is new of it counts
void opBasePower(const RA3ScriptAction *a)
{
	const Int wanted = namedOrdersOn() ? std::max(0, actInt(a, 1, 0)) : actInt(a, 1, 0);
	for (Player *p : playersOf(a, 0))
	{
		Int &has = state().playerBasePower[p->getPlayerIndex()];
		if (p->getEnergy() == nullptr || (namedOrdersOn() && has == wanted))
			continue;
		// (0x84C6D0, 0x8490B0, E1) what is new of it in one step: no moment without the old one. GGC_RA3_BASE_POWER_ONCE_OLD=1: off, then on
		if (sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_BASE_POWER_ONCE_OLD")))
		{
			p->getEnergy()->adjustPower(std::abs(wanted - has), wanted > has);
			has = wanted;
			continue;
		}
		if (has != 0)
			p->getEnergy()->adjustPower(has, FALSE);
		if (wanted != 0)
			p->getEnergy()->adjustPower(wanted, TRUE);
		has = wanted;
	}
}

/** (0x871100, 0x6EC8C0, E2) every module of that power hears the word: not available holds its clock once more, available lets go once, one that
	* starts held too. The original does not ask whose module it is, so those of the other players hear it as well */
void tellPowerModules(const std::string &power, Bool held)
{
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() == nullptr)
			continue;
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		{
			RA3SpecialPowerModule *module = RA3SpecialPowerModule::fromBehavior(*m);
			const RA3SpecialPowerTemplate *of = module != nullptr ? module->getSpecialPowerTemplate() : nullptr;
			if (of != nullptr && RA3Tutorial::normalizeName(of->getName().str()) == power)
				module->pauseCountdown(held);
		}
	}
}

/// 0x584FA0, 0x841D40, 0x84D670: a power is on one of the player's two lists, or on none. A word that is none of the three does nothing.
/// GGC_RA3_POWER_WORD_HOLD_OLD=1: its modules hear nothing of it
void opPowerAvailability(const RA3ScriptAction *a)
{
	static const struct { const char *word; Int code; } s_words[] = {
		{ "Available", POWER_AVAIL_AVAILABLE }, { "Disabled", POWER_AVAIL_DISABLED }, { "Hidden", POWER_AVAIL_HIDDEN } };
	const std::string power = RA3Tutorial::normalizeName(actStr(a, 1).str());
	for (const auto &known : s_words)
		if (actStr(a, 2).compareNoCase(known.word) == 0 || (!namedOrdersOn() && known.code == POWER_AVAIL_AVAILABLE))
			for (const Player *p : playersOf(a, 0))
			{
				state().specialPowerAvail[p->getPlayerIndex()][power] = known.code;
				if (sage2ScriptsOn() && scriptSwitchOn(GGC_LOGIC_ENV("GGC_RA3_POWER_WORD_HOLD_OLD")))
					tellPowerModules(power, known.code != POWER_AVAIL_AVAILABLE);
			}
}

/// 0x59AAE0, 0x5994B0, 0x779A70, 0x75DD90: a list is there from its first name on, and gone with its last
void opObjectList(const RA3ScriptAction *a, Bool add)
{
	const std::string type = RA3Tutorial::normalizeName(actStr(a, 0).str());
	const std::string list = toLowerStr(actStr(a, 1).str());
	if (type.empty() || list.empty())
		return;
	std::map<std::string, std::set<std::string> > &lists = state().objectLists;
	if (add)
	{
		lists[list].insert(type);
		return;
	}
	const auto known = lists.find(list);
	if (known != lists.end() && known->second.erase(type) != 0 && known->second.empty())
		lists.erase(known);
}

// ---- flags, counters and timers (0x5AE1A0's own cases)

/// 0x58A820: the counter of that name, there from now on
ScriptCounter &counterOf(const RA3ScriptAction *a, Int parameter)
{
	return state().counters[variableKey(actStr(a, parameter))];
}

/// 0x600A80: no lot is drawn when the lower one is not lower
Int drawn(Int low, Int high)
{
	return low < high ? GameLogicRandomValue(low, high) : low;
}

/// GGC_RA3_SCRIPT_COUNTER_OLD=1: as before
Bool byOlderCounters(const RA3ScriptAction *a)
{
	if (countersOn())
		return FALSE;
	executeOldAction(a, nullptr);
	return TRUE;
}

/// 0x58B240
void opSetFlag(const RA3ScriptAction *a)
{
	if (!byOlderCounters(a))
		state().flags[variableKey(actStr(a, 0))] = actInt(a, 1, 0) != 0;
}

/// 0x58B390: how long, and it runs: so many frames, or seconds. By lot it is a whole number of either
void opStartTimer(const RA3ScriptAction *a, Bool seconds, Bool byLot)
{
	if (byOlderCounters(a))
		return;
	ScriptCounter &timer = counterOf(a, 0);
	if (seconds)
	{
		const Real time = byLot ? static_cast<Real>(drawn(static_cast<Int>(actReal(a, 1, 0.0f)), static_cast<Int>(actReal(a, 2, 0.0f)))) : actReal(a, 1, 0.0f);
		timer.value = secondsToFrames(time);
	}
	else
		timer.value = byLot ? drawn(actInt(a, 1, 0), actInt(a, 2, 0)) : actInt(a, 1, 0);
	timer.duration = timer.value;
	timer.seconds = seconds;
	timer.running = TRUE;
}

/// 0x5AE1A0's case 2, 0x58AF90: only the number: one that runs goes on from there. (310, 311: in seconds, by lot any part of one)
void opSetCounter(const RA3ScriptAction *a, Bool seconds, Bool byLot)
{
	if (byOlderCounters(a))
		return;
	ScriptCounter &counter = counterOf(a, 0);
	if (seconds)
	{
		const Real low = actReal(a, 1, 0.0f), high = actReal(a, 2, 0.0f);
		counter.value = secondsToFrames(!byLot ? low : high > low ? GameLogicRandomValueReal(low, high) : high);		// (0x600B10)
	}
	else
		counter.value = byLot ? drawn(actInt(a, 1, 0), actInt(a, 2, 0)) : actInt(a, 1, 0);
	counter.seconds = seconds;
}

/// 0x58AF90 with another counter: what it is shown as stays; one nobody has set gives a plain 0
void opCounterToCounter(const RA3ScriptAction *a)
{
	if (byOlderCounters(a))
		return;
	const auto other = state().counters.find(variableKey(actStr(a, 1)));
	const Bool known = other != state().counters.end();
	const Int value = known ? other->second.value : 0;
	ScriptCounter &counter = counterOf(a, 0);
	counter.value = value;
	if (!known)
		counter.seconds = FALSE;
}

/// 0x58B170, 0x58B1B0
void opChangeCounter(const RA3ScriptAction *a, Int sign)
{
	if (!byOlderCounters(a))
		counterOf(a, 1).value += sign * actInt(a, 0, 0);
}

/// 0x591820, 0x5918C0: more, less, times, divided by; any other way leaves it as it is. (The original divides by nothing too, and falls over)
void opCounterMath(const RA3ScriptAction *a, Bool byCounter)
{
	if (byOlderCounters(a))
		return;
	const Int with = byCounter ? numberOf(actStr(a, 2)) : actInt(a, 2, 0);
	Int &value = counterOf(a, 0).value;
	switch (actInt(a, 1, 0))
	{
		case 0: value += with; break;
		case 1: value -= with; break;
		case 2: value *= with; break;
		case 3: value = with != 0 ? value / with : value; break;
		default: break;
	}
}

/// 0x58B580: longer or shorter; the time is rounded up after its sign is on
void opChangeTimer(const RA3ScriptAction *a, Real sign)
{
	if (!byOlderCounters(a))
		counterOf(a, 1).value += secondsToFrames(sign * actReal(a, 0, 0.0f));
}

/// 0x58B510
void opStopTimer(const RA3ScriptAction *a)
{
	if (!byOlderCounters(a))
		counterOf(a, 0).running = FALSE;
}

/// 0x58B540: goes on with what is left of it, if anything is
void opRestartTimer(const RA3ScriptAction *a)
{
	if (byOlderCounters(a))
		return;
	ScriptCounter &timer = counterOf(a, 0);
	if (timer.value > 0)
		timer.running = TRUE;
}

// ---- scripts about scripts

/// 0x58B6B0, 0x58B760: the group and the script of that name; and it is asked again, or not, for the team the script was called for (0x842FD0)
void opEnableScript(const RA3ScriptAction *a, Bool on)
{
	if (byOlderCounters(a))
		return;
	const AsciiString &name = actStr(a, 0);
	const FoundScript found = findScoped(name);
	if (found.group != nullptr)
		found.group->setActive(on);
	if (found.script != nullptr)
		found.script->setActive(on);
	enableTeamScripts(found.owner, name, on);
}

/// 0x59A8E0, 0x59A9C0: behind what the unit or the team has to do already; a team stops first (0x82C830)
void opRunSequence(const RA3ScriptAction *a, Bool ofTeam)
{
	if (!countersOn() || !sequenceOn())
	{
		executeOldAction(a, nullptr);
		return;
	}
	SequentialScript run;
	Team *team = ofTeam ? resolveTeam(actStr(a, 0)) : nullptr;
	const Object *unit = ofTeam ? nullptr : resolveUnit(actStr(a, 0));
	if (team == nullptr && unit == nullptr)
		return;
	const FoundScript found = findScoped(actStr(a, 1));
	if (found.script == nullptr)
		return;
	run.script = found.script;
	run.owner = found.owner;
	if (team != nullptr)
	{
		stopTeam(team);
		run.teamID = team->getID();
	}
	else
		run.objectID = unit->getID();
	appendSequence(run);
}

/// 0x598280, 0x595690: all of them are dropped; a team is then no longer the one at hand (+97636, +97644)
void opStopSequences(const RA3ScriptAction *a, Bool ofTeam)
{
	if (!countersOn() || !sequenceOn())
	{
		executeOldAction(a, nullptr);
		return;
	}
	MapScriptState &st = state();
	SequentialScript target;
	if (!ofTeam)
	{
		const Object *unit = resolveUnit(actStr(a, 0));
		if (unit == nullptr)
			return;
		target.objectID = unit->getID();
		stopSequences(target);
		return;
	}
	const Team *team = resolveTeam(actStr(a, 0));
	if (team == nullptr)
		return;
	target.teamID = team->getID();
	stopSequences(target);
	if (st.callingTeam == team)
		st.callingTeam = nullptr;
	if (st.conditionTeam == team->getID())
		st.conditionTeam = TEAM_ID_INVALID;
}

/// 0x598480, 0x58AA70: one reference like another there is of a unit; the object has no new name by that
void opUnitReferenceToReference(const RA3ScriptAction *a)
{
	MapScriptState &st = state();
	std::string owner, name;
	splitName(actStr(a, 1).str(), owner, name);
	const auto from = st.unitRefs.find(referenceKey(owner, AsciiString(name.c_str())));
	if (from != st.unitRefs.end())
	{
		const ObjectID id = from->second;
		st.unitRefs[referenceKey(st.scope, actStr(a, 0))] = id;
	}
}

/// 0x5917C0, 0x58ABB0: the name stands for the team there is now. (The original does not ask whether there is one, and reads from nowhere: here
/// nothing happens then)
void opTeamReference(const RA3ScriptAction *a)
{
	if (const Team *team = resolveTeam(actStr(a, 1)))
		state().teamRefs[state().scope + '\n' + actStr(a, 0).str()] = team->getID();
}

/// 0x5917C0, 0x58AC60
void opTeamReferenceToReference(const RA3ScriptAction *a)
{
	MapScriptState &st = state();
	std::string owner, name;
	splitName(actStr(a, 1).str(), owner, name);
	const auto from = st.teamRefs.find(owner + '\n' + name);
	if (from != st.teamRefs.end())
	{
		const UnsignedInt id = from->second;
		st.teamRefs[st.scope + '\n' + actStr(a, 0).str()] = id;
	}
}

/// 0x58B240 with its flag: as the other flag is; one nobody has set is off
void opFlagToFlag(const RA3ScriptAction *a)
{
	std::map<std::string, bool> &flags = state().flags;
	const auto other = flags.find(variableKey(actStr(a, 1)));
	const bool on = other != flags.end() && other->second;
	flags[variableKey(actStr(a, 0))] = on;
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
	Object *u = opParityOn() ? unitOrRemains(actStr(a, 0)) : resolveUnit(actStr(a, 0));
	if (!u || !u->getAIUpdateInterface() || !u->getControllingPlayer())
		return;
	const Bool parity = opParityOn();
	Object *best = nullptr;
	Real nearest = 0.0f;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const ContainModuleInterface *contain = obj != u && obj->isKindOf(KINDOF_STRUCTURE) && !obj->isDestroyed() ? obj->getContain() : nullptr;
		if (!contain || !contain->isGarrisonable() || !objectMatchesKindOfName(obj, "GARRISON"))
			continue;
		if (parity && (obj->isEffectivelyDead() || obj->getContainedBy()
			|| RA3WeaponStatuses::isOn(obj, "NOT_IN_WORLD") || obj->isOffMap() != u->isOffMap()))
			continue;
		const PlayerMaskType who = contain->getPlayerWhoEntered();
		if (who != 0 && who != u->getControllingPlayer()->getPlayerMask())
			continue;
		const Real dz = parity ? (obj->getPosition()->z - u->getPosition()->z) : 0.0f;
		const Real distance = sqr(obj->getPosition()->x - u->getPosition()->x) + sqr(obj->getPosition()->y - u->getPosition()->y) + dz * dz;
		if (!best || distance < nearest)
		{
			best = obj;
			nearest = distance;
		}
	}
	if (best)
		u->getAIUpdateInterface()->aiEnter(best, CMD_FROM_SCRIPT);
}

/// (0x57D700, 0x585270, 0x585430) of each player's nearest one the nearest to the team (3D), and the team goes there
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
	moveTeamToNearest(a, [a](const Coord3D &from, const Player *p) -> const Object * { return nearestOfType(from, actStr(a, 1), p, FALSE); });
}

/// 0x58E800: as many of the others as fit, by the engine's own packing (PartitionSolver, the fast one)
void opTeamLoadTransports(const RA3ScriptAction *a)
{
	EntriesVec units;
	SpacesVec transports;
	Team *team = resolveTeam(actStr(a, 0));
	if (!team)
		return;
	if (opParityOn())
	{
		for (const Object *m : membersOf(team))
		{
			if (!m)
				continue;
			if (m->isKindOf(KINDOF_TRANSPORT))
			{
				if (m->getContain())
					transports.push_back(std::make_pair(m->getID(), static_cast<UnsignedInt>(m->getContain()->getContainMax())));
			}
			else
			{
				const Object *passenger = m;
				if (const Object *squad = RA3HordeMemberUpdate::squadOf(m))
					passenger = squad;		// (0x58E800: roll squad member up to parent HORDE and deduplicate)
				const ObjectID pid = passenger->getID();
				const Bool seen = std::any_of(units.begin(), units.end(), [pid](const std::pair<ObjectID, UnsignedInt> &e) { return e.first == pid; });
				if (!seen)
					units.push_back(std::make_pair(pid, static_cast<UnsignedInt>(passenger->getTransportSlotCount())));
			}
		}
	}
	else
	{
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
	if (const Object *target = nearestOfType(*u->getPosition(), actStr(a, 1), nullptr, FALSE))
	{
		const Coord3D to = *target->getPosition();
		u->getAIUpdateInterface()->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
	}
}

/// 0x804A00: the middle of those that are mobile (0x717410) with an AI and in the world; if there are none, of all in the world
Coord3D middleOfGroup(const std::vector<Object *> &members)
{
	Coord3D middle;
	const Bool parity = opParityOn();
	for (const Bool picked : { TRUE, FALSE })
	{
		Int n = 0;
		middle.zero();
		for (const Object *m : members)
		{
			const Bool allowed = parity
				? (!RA3WeaponStatuses::isOn(m, "NOT_IN_WORLD")
					&& (!picked || (m->isMobile() && m->getAI() != nullptr)))
				: (!m->isDisabledByType(DISABLED_HELD) && (!picked || m->isSelectable()));
			if (allowed)
			{
				middle.add(*m->getPosition());
				++n;
			}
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
	const Bool parity = opParityOn();
	Object *best = nullptr;
	Real nearest = 0.0f;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj == user || obj->getContainedBy() || obj->isDestroyed() || obj->getRelationship(user) != ENEMIES || obj->isKindOf(KINDOF_INERT))
			continue;
		if (parity)
		{
			if (obj->isEffectivelyDead() || obj->isOffMap() != user->isOffMap()
				|| RA3WeaponStatuses::isOn(obj, "NOT_IN_WORLD"))
				continue;
			if (atPlace && !mayAutoAcquire(user) && objectMatchesKindOfName(obj, "NOT_AUTOACQUIRABLE"))
				continue;		// (0x57C080, 0x717540: NOT_AUTOACQUIRABLE only excluded on NEED_TARGET_POS when user cannot auto-acquire)
		}
		else if (obj->isKindOf(KINDOF_UNATTACKABLE) || objectMatchesKindOfName(obj, "NOT_AUTOACQUIRABLE"))
		{
			continue;
		}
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
		runTeamCommand(m, actStr(a, 1), atPlace ? nullptr : best, atPlace ? &place : nullptr);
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

/// 0x5924E0, 0x7437E0: advances directly to the next rank template
void opUnitGainLevel(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	RA3ExperienceTracker *tracker = u ? RA3ObjectExtension::experienceTracker(u) : nullptr;
	if (!tracker)
		return;
	if (opParityOn())
		tracker->gainOneRankDirect(actBool(a, 1));
	else if (tracker->canGainExpForLevel(1))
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

/// 0x597570: where the first of the team is; the sound of the player at this machine, or of the one he watches (0x5B0F60)
void opPlaySoundAtTeam(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 1));
	const std::vector<Object *> members = membersOf(team);
	const Object *first = members.empty() ? nullptr : members.front();
	if (first && opParityOn())
		if (const RA3HordeContain *horde = RA3HordeContain::of(first))
			if (const Object *speaker = horde->getSpeaker())
				first = speaker;		// (0x597570: unwrap KINDOF_HORDE to squad speaker ID)
	if (!first || !playable(actStr(a, 0)))
		return;
	AudioEventRTS sound(actStr(a, 0), first->getID());
	play(sound, actStr(a, 0), sidesOn() ? rts::getObservedOrLocalPlayer() : first->getControllingPlayer());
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
		{ "ALLOW_DISALLOW_ALL_BUILDINGS", opAllowDisallowAllBuildings },
		{ "TECHTREE_MODIFY_BUILDABILITY_OBJECT", opTechtreeModifyBuildability },
		{ "NAMED_SET_TOPPLE_DIRECTION", opNamedSetToppleDirection },
		{ "PLAYER_DISABLE_BASE_CONSTRUCTION", [](const RA3ScriptAction *a) { opSetCanBuildBase(a, FALSE); } },
		{ "PLAYER_ENABLE_BASE_CONSTRUCTION", [](const RA3ScriptAction *a) { opSetCanBuildBase(a, TRUE); } },
		{ "PLAYER_DISABLE_UNIT_CONSTRUCTION", [](const RA3ScriptAction *a) { opSetCanBuildUnits(a, FALSE); } },
		{ "PLAYER_ENABLE_UNIT_CONSTRUCTION", [](const RA3ScriptAction *a) { opSetCanBuildUnits(a, TRUE); } },
		{ "PLAYER_DISABLE_FACTORIES", [](const RA3ScriptAction *a) { opSetFactoriesEnabled(a, FALSE); } },
		{ "PLAYER_ENABLE_FACTORIES", [](const RA3ScriptAction *a) { opSetFactoriesEnabled(a, TRUE); } },
		{ "PLAYER_SET_ALLY_BUILDABILITY", opSetAllyBuildability },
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
		{ "TEAM_STOP_AND_DISBAND", opTeamStopAndDisband },
		{ "TEAM_USE_COMMANDBUTTON_ABILITY", opTeamCommand },
		{ "TEAM_USE_COMMANDBUTTON_ABILITY_ON_NAMED", opTeamCommandOnNamed },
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
		{ "CREATE_REINFORCEMENT_TEAM", [](const RA3ScriptAction *a) { opReinforce(a, FALSE); } },
		{ "CREATE_REINFORCEMENT_TEAM_AT_UNIT_POSITION", [](const RA3ScriptAction *a) { opReinforce(a, TRUE); } },
		{ "SKIRMISH_AI_SET_ENEMY_PLAYER_PRIORITY", opEnemyPriority },
		{ "SKIRMISH_AI_SET_FAVORED_ENEMY", opFavoredEnemy },
		{ "SKIRMISH_AI_MAKE_BASE", opMakeBase },
		{ "SKIRMISH_AI_USE_REPAIRS", [](const RA3ScriptAction *a) { opComputerUses(a, FALSE); } },
		{ "SKIRMISH_AI_USE_REBUILD_SYSTEM", [](const RA3ScriptAction *a) { opComputerUses(a, TRUE); } },
		{ "PLAYER_ALLOWED_TOBE_COOPAI", [](const RA3ScriptAction *a) { executeOldAction(a, nullptr); } },		// (opAllowCoop: runCheckedAction)
		{ "ALLOW_DISALLOW_ONE_UPGRADE", opAllowUpgrade },
		{ "REDALERT_DISABLE_THREAT_LEVEL_BONUS", opNoRedAlertBonus },
		{ "REGISTER_OBJECT_VS_OBJECT_KILL_RECORDING", opCountKills },
		{ "STORE_OBJECT_KILL_COUNT_TO_COUNTER", opKillsToCounter },
		{ "MAP_REVEAL_ALL_PERM", [](const RA3ScriptAction *a) { opRevealAll(a, TRUE); } },
		{ "MAP_REVEAL_ALL_UNDO_PERM", [](const RA3ScriptAction *a) { opRevealAll(a, FALSE); } },
		{ "MAP_UNDO_REVEAL_PERMANENTLY_AT_WAYPOINT", opUndoReveal },
		{ "MAP_UNDO_REVEAL_PERMANENTLY_IN_TRIGGER", opUndoReveal },
		{ "MAP_SWITCH_BORDER", [](const RA3ScriptAction *a) { switchMapBorder(actInt(a, 0, 0)); } },		// 0x556730, 0x85FF10
		{ "HUMAN_IMPASSABLE_AREA", opCloseArea },
		{ "ATTACK_MOVE_TEAM_TO_NAMED_OBJECT", opTeamAttackMoveToNamed },
		{ "SET_MISSION_OBJECTIVE_STATUS", [](const RA3ScriptAction *a) { opObjective(a, actInt(a, 1, 0)); } },
		{ "MARK_MISSION_OBJECTIVE_COMPLETED", [](const RA3ScriptAction *a) { opObjective(a, RA3Tutorial::OBJECTIVE_COMPLETED); } },
		{ "ADD_TO_INTELL_DATABASE", [](const RA3ScriptAction *a) {
			const AsciiString raw = actStr(a, 0);
			if (raw.isNotEmpty())
				RA3CampaignData5::recordMissionIntelGathered(raw.str());
		} },
		{ "SET_MISSION_HOT_SPOT_ACTIVENESS", [](const RA3ScriptAction *a) { RA3Tutorial::setHotSpotActiveness(actStr(a, 0).str(), actBool(a, 1) != FALSE); } },	// 0x556B70, 0x4DF9B0
		{ "FADE_OUT_TO_BLACK", [](const RA3ScriptAction *a) { RA3Tutorial::fadeToBlack(actReal(a, 0, 0.0f)); } },		// 0x577270
		{ "FADE_IN_FROM_BLACK", [](const RA3ScriptAction *a) { RA3Tutorial::fadeInFromBlack(actReal(a, 0, 0.0f)); } },		// 0x577200
		{ "CAMERA_LETTERBOX_BEGIN", [](const RA3ScriptAction *) { opLetterbox(TRUE, FALSE); } },
		{ "CAMERA_LETTERBOX_BEGIN_WITH_RADAR", [](const RA3ScriptAction *) { opLetterbox(TRUE, TRUE); } },
		{ "CAMERA_LETTERBOX_END", [](const RA3ScriptAction *) { opLetterbox(FALSE, FALSE); } },
		{ "DISPLAY_TUTORIAL_TEXT", [](const RA3ScriptAction *a) { RA3Tutorial::showTutorialText(actStr(a, 0).str()); } },		// 0x57E0E0, 0x577B00
		{ "HIDE_TUTORIAL_TEXT", [](const RA3ScriptAction *) { RA3Tutorial::hideTutorialText(); } },		// 0x57E0E0 with no text
		{ "FLASH_MOUSE_HUD_FIXED_ELEMENT", [](const RA3ScriptAction *a) { RA3Tutorial::setFlashHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE); } },	// 0x57E0F0
		{ "DISABLE_MOUSE_HUD_FIXED_ELEMENT", [](const RA3ScriptAction *a) { RA3Tutorial::setDisableHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE); } },	// 0x57E1C0
		{ "FLASH_UI_BUILD_BUTTON", [](const RA3ScriptAction *a) {
			if (!opParityOn() || resolveThingTemplate(actStr(a, 0).str()) != nullptr)
				RA3Tutorial::setFlashBuildButton(actStr(a, 0).str(), actBool(a, 1) != FALSE); } },	// 0x57E190
		{ "SET_COOP_AI_COMMAND_UI_ENABLED", [](const RA3ScriptAction *a) { RA3Tutorial::setCoopAIEnabled(actBool(a, 0) != FALSE); } },	// 0x5779C0
		{ "PATH_MUSIC_ENABLE_SPECIFIC_DYNAMIC_SYSTEM", [](const RA3ScriptAction *a) {		// 0x5565F0, 0x9168C0
			RA3AudioSettings4::setDynamicStateSet(actStr(a, 0).str());
			RA3AudioSettings4::setDynamicSystemEnabled(TRUE); } },
		{ "RESET_CAMERA", opResetCamera },
		{ "DESELECT", opDeselect },
		{ "MOVE_NAMED_UNIT_TO", opMoveNamed },
		{ "ATTACK_MOVE_NAMED_UNIT_TO", opAttackMoveNamed },
		{ "NAMED_STOP", opStopNamed },
		{ "NAMED_ATTACK_NAMED", [](const RA3ScriptAction *a) { opNamedAttackNamed(a, FALSE); } },
		{ "NAMED_FORCE_ATTACK_NAMED", [](const RA3ScriptAction *a) { opNamedAttackNamed(a, TRUE); } },
		{ "NAMED_FORCE_ATTACK_WAYPOINT", opNamedAttackWaypoint },
		{ "NAMED_ATTACK_AREA", opNamedAttackArea },
		{ "NAMED_FOLLOW_WAYPOINTS", [](const RA3ScriptAction *a) { opNamedFollowPath(a, FALSE); } },
		{ "NAMED_FOLLOW_WAYPOINTS_EXACT", [](const RA3ScriptAction *a) { opNamedFollowPath(a, TRUE); } },
		{ "NAMED_EXIT_BUILDING", opNamedExit },
		{ "UNIT_IDLE_FOR_FRAMECOUNT", [](const RA3ScriptAction *a) { opNamedIdle(a, FALSE); } },
		{ "UNIT_IDLE_FOR_SECONDS", [](const RA3ScriptAction *a) { opNamedIdle(a, TRUE); } },
		{ "TEAM_IDLE_FOR_FRAMECOUNT", [](const RA3ScriptAction *a) { opTeamIdleFor(a, FALSE); } },
		{ "TEAM_IDLE_FOR_SECONDS", [](const RA3ScriptAction *a) { opTeamIdleFor(a, TRUE); } },
		{ "TEAM_GUARD_FOR_SECONDS", opTeamGuardFor },
		{ "NAMED_KILL", opKillNamed },
		{ "NAMED_DAMAGE", opDamageNamed },
		{ "UNIT_CHANGE_OBJECT_STATUS", [](const RA3ScriptAction *a) { opChangeStatus(a, FALSE); } },
		{ "TEAM_CHANGE_OBJECT_STATUS", [](const RA3ScriptAction *a) { opChangeStatus(a, TRUE); } },
		{ "UNIT_AFFECT_OBJECT_PANEL_FLAGS", [](const RA3ScriptAction *a) { opPanelFlag(a, FALSE); } },
		{ "TEAM_AFFECT_OBJECT_PANEL_FLAGS", [](const RA3ScriptAction *a) { opPanelFlag(a, TRUE); } },
		{ "UNIT_SET_MODELCONDITION_GENERIC", opShowCondition },
		{ "UNIT_SET_MODELCONDITION_FOR_DURATION", [](const RA3ScriptAction *a) { opShowConditionFor(a, FALSE); } },
		{ "TEAM_SET_MODELCONDITION_FOR_DURATION", [](const RA3ScriptAction *a) { opShowConditionFor(a, TRUE); } },
		{ "UNIT_CLEAR_MODELCONDITION", [](const RA3ScriptAction *a) {
			Object *u = statusModelCondParityOn() ? unitOrRemains(actStr(a, 0)) : resolveUnit(actStr(a, 0));
			applyModelConditionToObject(u, actStr(a, 1), 0.0f, FALSE); } },	// 0x591140
		{ "NAMED_RECEIVE_UPGRADE", [](const RA3ScriptAction *a) { opNamedUpgrade(a, TRUE); } },
		{ "NAMED_REMOVE_UPGRADE", [](const RA3ScriptAction *a) { opNamedUpgrade(a, FALSE); } },
		{ "TEAM_UPGRADE", opTeamUpgrade },
		{ "NAMED_SET_SPECIAL_POWER_COUNTDOWN", opPowerCountdown },
		{ "PLAYER_LOCK_PLAYER_TECH", opLockTech },
		{ "PLAYER_TOGGLE_RESOURCE_SHARING", opShareIncome },
		{ "PLAYER_RELATES_PLAYER", opPlayerRelation },
		{ "PLAYER_SET_BASE_POWER", opBasePower },
		{ "PLAYER_SPECIAL_POWER_AVAILABILITY", opPowerAvailability },
		{ "OBJECTLIST_ADDOBJECTTYPE", [](const RA3ScriptAction *a) { opObjectList(a, TRUE); } },
		{ "OBJECTLIST_REMOVEOBJECTTYPE", [](const RA3ScriptAction *a) { opObjectList(a, FALSE); } },
		{ "SET_FLAG", opSetFlag },
		{ "SET_TIMER", [](const RA3ScriptAction *a) { opStartTimer(a, FALSE, FALSE); } },
		{ "SET_MILLISECOND_TIMER", [](const RA3ScriptAction *a) { opStartTimer(a, TRUE, FALSE); } },
		{ "SET_RANDOM_TIMER", [](const RA3ScriptAction *a) { opStartTimer(a, FALSE, TRUE); } },
		{ "SET_RANDOM_MSEC_TIMER", [](const RA3ScriptAction *a) { opStartTimer(a, TRUE, TRUE); } },
		{ "STOP_TIMER", opStopTimer },
		{ "RESTART_TIMER", opRestartTimer },
		{ "ADD_TO_MSEC_TIMER", [](const RA3ScriptAction *a) { opChangeTimer(a, 1.0f); } },
		{ "SUB_FROM_MSEC_TIMER", [](const RA3ScriptAction *a) { opChangeTimer(a, -1.0f); } },
		{ "SET_COUNTER", [](const RA3ScriptAction *a) { opSetCounter(a, FALSE, FALSE); } },
		{ "SET_RANDOM_COUNTER", [](const RA3ScriptAction *a) { opSetCounter(a, FALSE, TRUE); } },
		{ "SET_COUNTER_IN_SECONDS", [](const RA3ScriptAction *a) { opSetCounter(a, TRUE, FALSE); } },
		{ "SET_RANDOM_COUNTER_IN_SECONDS", [](const RA3ScriptAction *a) { opSetCounter(a, TRUE, TRUE); } },
		{ "SET_COUNTER_TO_COUNTER", opCounterToCounter },
		{ "INCREMENT_COUNTER", [](const RA3ScriptAction *a) { opChangeCounter(a, 1); } },
		{ "DECREMENT_COUNTER", [](const RA3ScriptAction *a) { opChangeCounter(a, -1); } },
		{ "COUNTER_MATH_COUNTER", [](const RA3ScriptAction *a) { opCounterMath(a, TRUE); } },
		{ "COUNTER_MATH_VALUE", [](const RA3ScriptAction *a) { opCounterMath(a, FALSE); } },
		{ "NO_OP", opNothing },		// 0x5AE1A0's case 5
		{ "ENABLE_SCRIPT", [](const RA3ScriptAction *a) { opEnableScript(a, TRUE); } },
		{ "DISABLE_SCRIPT", [](const RA3ScriptAction *a) { opEnableScript(a, FALSE); } },
		{ "CALL_SUBROUTINE", [](const RA3ScriptAction *a) { if (!byOlderCounters(a)) callSubroutine(actStr(a, 0)); } },		// 0x5ADFD0
		{ "UNIT_EXECUTE_SEQUENTIAL_SCRIPT", [](const RA3ScriptAction *a) { opRunSequence(a, FALSE); } },
		{ "TEAM_EXECUTE_SEQUENTIAL_SCRIPT", [](const RA3ScriptAction *a) { opRunSequence(a, TRUE); } },
		{ "UNIT_STOP_SEQUENTIAL_SCRIPT", [](const RA3ScriptAction *a) { opStopSequences(a, FALSE); } },
		{ "TEAM_STOP_SEQUENTIAL_SCRIPT", [](const RA3ScriptAction *a) { opStopSequences(a, TRUE); } },
		{ "SET_UNIT_REFERENCE_TO_REFERENCE", opUnitReferenceToReference },
		{ "SET_TEAM_REFERENCE", opTeamReference },
		{ "SET_TEAM_REFERENCE_TO_REFERNECE", opTeamReferenceToReference },
		{ "SET_FLAG_TO_FLAG", opFlagToFlag },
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
		{ "TEAM_TRANSFER_TO_PLAYER", opTeamDefects },
		{ "PLAYER_TRANSFER_OWNERSHIP_PLAYER", opPlayerTransfer },
		{ "UNIT_SET_TEAM", [](const RA3ScriptAction *a) { handOver(resolveUnit(actStr(a, 0)), resolveTeam(actStr(a, 1), TRUE)); } },
		{ "NAMED_TRANSFER_OWNERSHIP_PLAYER", [](const RA3ScriptAction *a) {
			Player *p = resolvePlayer(actStr(a, 1));
			Object *u = resolveUnit(actStr(a, 0));
			Team *to = p ? teamToGiveTo(p) : nullptr;
			if (u && to)
			{
				handOver(u, to);
				if (opParityOn())
				{
					if (const ContainModuleInterface *cm = u->getContain())
						if (!cm->isGarrisonable())
							handPassengersTo(u, to);		// (0x58F5C0 -> 0x79F5D0: transfer non-garrison transport passengers)
					if (RA3HordeContain *horde = RA3HordeContain::of(u))
						for (const ObjectID mid : horde->getMemberIDs())
							if (Object *member = TheGameLogic->findObjectByID(mid))
								handOver(member, to);
				}
			} } },		// 0x58F5C0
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
		{ "MOVIE_PLAY_FULLSCREEN", opMovieFullscreen },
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

// ---- SAGE 2.0 actions used by C&C3 single-player campaign missions (ra3_1.12.game IDA E1/E2)

/// CC3 campaign objective link with presentation settings (param 0 = 1-based objective index, param 1 = object/waypoint, param 2 = presentation id)
void opLinkObjectivePresentation(const RA3ScriptAction *a, Bool waypoint)
{
	RA3Tutorial::MissionLink link;
	if (!linkOf(a, waypoint, link))
		return;
	if (actStr(a, 2).isNotEmpty())
		link.category = actStr(a, 2).str();
	RA3Tutorial::setObjectiveLink(objectiveIdOf(a, 0).c_str(), link, true);
}

/// 0x58FF30 (E1): fires player's special power at nearest object of type/list from team's shownMembers center
void opFirePowerOnNearestAnyOwner(const RA3ScriptAction *a)
{
	const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
	Team *team = resolveTeam(actStr(a, 3));
	if (!sp || !team)
		return;
	const Coord3D middle = middleOf(shownMembers(membersOf(team)));
	if (const Object *best = nearestOfType(middle, actStr(a, 2), nullptr))
		firePowerAt(a, sp, *best->getPosition());
}

/// 0x584310 (E1): one-shot shroud reveal inside trigger area (perm reveal followed immediately by undo-perm reveal)
void opMapRevealInTrigger(const RA3ScriptAction *a)
{
	NamedShroudReveal reveal;
	reveal.area = actStr(a, 0);
	reveal.playerMask = maskOf(playersOf(a, 1));
	if (reveal.playerMask == 0 || !resolveTriggerArea(reveal.area))
		return;
	lookAtArea(reveal, TRUE);
	lookAtArea(reveal, FALSE);
}

/// 0x5901E0 (E1): single-unit command button on nearest enemy unit
void opNamedCommandOnNearestEnemy(const RA3ScriptAction *a)
{
	Object *user = resolveUnit(actStr(a, 0));
	RA3UIData::Command command;
	if (!user || !RA3UIData::command(actStr(a, 1).str(), command))
		return;
	const RA3SpecialPowerTemplate *sp = command.power.empty() ? nullptr : resolveSpecialPowerTemplate(command.power.c_str());
	const RA3UpgradeTemplate *upgrade = command.upgrade.empty() ? nullptr : resolveUpgradeTemplate(command.upgrade.c_str());
	if ((sp && !canUsePowerNow(user, sp))
		|| (!sp && upgrade && (!RA3ObjectExtension::affectedByUpgrade(user, upgrade) || RA3ObjectExtension::hasUpgrade(user, upgrade))))
		return;
	const Coord3D &from = *user->getPosition();
	const Bool atPlace = (command.options & 0x100) != 0;
	Object *best = nullptr;
	Real nearest = 0.0f;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj == user || obj->getContainedBy() || obj->isDestroyed() || obj->isEffectivelyDead()
			|| obj->getRelationship(user) != ENEMIES || obj->isKindOf(KINDOF_INERT)
			|| obj->isOffMap() != user->isOffMap() || RA3WeaponStatuses::isOn(obj, "NOT_IN_WORLD"))
			continue;
		if (atPlace && !mayAutoAcquire(user) && objectMatchesKindOfName(obj, "NOT_AUTOACQUIRABLE"))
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
	runTeamCommand(user, actStr(a, 1), atPlace ? nullptr : best, atPlace ? &place : nullptr);
}

/// 0x5AE1A0 case 110 (E1): SET_ATTACK_PRIORITY_THING (supports single ThingTemplate or state().objectLists)
void opSetAttackPriorityThing(const RA3ScriptAction *a)
{
	if (!TheScriptEngine)
		return;
	AttackPriorityInfo *info = TheScriptEngine->findAttackInfo(actStr(a, 0), TRUE);
	if (!info)
		return;
	const Int prio = actInt(a, 2, 0);
	const auto list = state().objectLists.find(toLowerStr(actStr(a, 1).str()));
	if (list != state().objectLists.end())
	{
		for (const std::string &typeName : list->second)
			if (const ThingTemplate *tmpl = resolveThingTemplate(typeName.c_str()))
				info->setPriority(tmpl, prio);
		return;
	}
	if (const ThingTemplate *tmpl = resolveThingTemplate(actStr(a, 1).str()))
		info->setPriority(tmpl, prio);
}

/// TEAM_APPLY_ATTACK_PRIORITY_SET
void opTeamApplyAttackPrioritySet(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const AttackPriorityInfo *info = TheScriptEngine ? TheScriptEngine->getAttackInfo(actStr(a, 1)) : nullptr;
	if (!team || !info)
		return;
	if (info->getName().isNotEmpty())
		team->setAttackPriorityName(info->getName());
	for (Object *m : membersOf(team))
		if (AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr)
			ai->setAttackInfo(info);
}

/// 0x59A9C0 (E1): TEAM_EXECUTE_SEQUENTIAL_SCRIPT_LOOPING (stops team first, timesToLoop = count - 1)
void opTeamSequenceLooping(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const FoundScript found = findScoped(actStr(a, 1));
	if (!sequenceOn() || !team || !found.script)
		return;
	stopTeam(team);
	SequentialScript run;
	run.script = found.script;
	run.owner = found.owner;
	run.teamID = team->getID();
	run.timesToLoop = actInt(a, 2, 0) - 1;
	appendSequence(run);
}

/// Helper for 0x57D880 / 0x57D550: 3D-nearest object matching KindOf across all players from team's shownMembers center
Object *nearestObjectOfKindForTeam(Team *team, const AsciiString &kindName)
{
	if (!team)
		return nullptr;
	const Coord3D from = middleOf(shownMembers(membersOf(team)));
	Object *best = nullptr;
	Real bestDist = 99999.0f;
	for (Int pi = 0; pi < ThePlayerList->getPlayerCount(); ++pi)
	{
		const Player *p = ThePlayerList->getNthPlayer(pi);
		if (!p)
			continue;
		forEachInSet({ const_cast<Player *>(p) }, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
		{
			if (!obj || obj->isEffectivelyDead() || obj->isDestroyed() || !objectMatchesKindOfName(obj, kindName))
				return;
			Coord3D d = *obj->getPosition();
			d.sub(from);
			const Real dist = d.length();
			if (!best || dist < bestDist)
			{
				best = const_cast<Object *>(obj);
				bestDist = dist;
			}
		});
	}
	return best;
}

/// 0x57D880 (E1): TEAM_GUARD_NEAREST_KINDOF
void opTeamGuardNearestKindOf(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	Object *target = nearestObjectOfKindForTeam(team, actStr(a, 1));
	const std::vector<Object *> members = commandableMembers(team);
	if (target && !members.empty())
		if (TeamOrder group{members})
			for (Object *m : members)
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					ai->aiGuardObject(target, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
}

/// 0x57D550 (E1): TEAM_MOVE_TO_NEAREST_OBJECT_OF_KINDOF
void opTeamMoveToNearestKindAnyOwner(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	Object *target = nearestObjectOfKindForTeam(team, actStr(a, 1));
	const std::vector<Object *> members = commandableMembers(team);
	if (target && !members.empty())
		if (TeamOrder group{members})
		{
			if (RA3GroupOrders::teamsOwn())
				RA3GroupOrders::send(members, *target->getPosition(), FALSE, CMD_FROM_SCRIPT);
			else
				group->groupMoveToPosition(target->getPosition(), FALSE, CMD_FROM_SCRIPT);
		}
}

/// 0x57A970 (E1): TEAM_GUARD_POSITION
void opTeamGuardPosition(const RA3ScriptAction *a)
{
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	const std::vector<Object *> members = commandableMembers(resolveTeam(actStr(a, 0)));
	if (wp && !members.empty())
		if (TeamOrder group{members})
			for (Object *m : members)
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					ai->aiGuardPosition(wp->getLocation(), GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
}

/// 0x57D810 -> 0x82D160 (E1): TEAM_GUARD_TEAM
void opTeamGuardTeam(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	Team *targetTeam = resolveTeam(actStr(a, 1));
	if (!team || !targetTeam)
		return;
	const std::vector<Object *> shown = shownMembers(membersOf(targetTeam));
	Object *lead = shown.empty() ? nullptr : shown.front();
	const std::vector<Object *> members = commandableMembers(team);
	if (lead && !members.empty())
		if (TeamOrder group{members})
			for (Object *m : members)
				if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					ai->aiGuardObject(lead, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
}

/// 0x57AA90 -> 0x82CED0 (E1): TEAM_HARVEST
void opTeamHarvest(const RA3ScriptAction *a)
{
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	const std::vector<Object *> members = commandableMembers(resolveTeam(actStr(a, 0)));
	if (!wp || members.empty())
		return;
	if (TeamOrder group{members})
		for (Object *m : members)
			if (AIUpdateInterface *ai = m->getAIUpdateInterface())
				ai->aiMoveToPosition(wp->getLocation(), CMD_FROM_SCRIPT);
}

/// 0x57AF30 (E1): TEAM_PANIC
void opTeamPanic(const RA3ScriptAction *a)
{
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
	{
		AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr;
		if (!ai)
			continue;
		Waypoint *start = TheTerrainLogic ? TheTerrainLogic->getClosestWaypointOnPath(m->getPosition(), actStr(a, 1)) : nullptr;
		if (!start)
			return;
		ai->chooseLocomotorSet(LOCOMOTORSET_PANIC);
		ai->aiPanic(start, CMD_FROM_SCRIPT);
	}
}

/// 0x57AEB0 (E1): TEAM_WANDER_IN_PLACE
void opTeamWanderInPlace(const RA3ScriptAction *a)
{
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		if (AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr)
		{
			ai->chooseLocomotorSet(LOCOMOTORSET_WANDER);
			ai->aiWanderInPlace(CMD_FROM_SCRIPT);
		}
}

/// 0x591440 (E1): UNIT_GIVE_EXPERIENCE_LEVEL (applies named ExperienceLevelTemplate and clears m_isTrainable)
void opUnitGiveExperienceLevel(const RA3ScriptAction *a)
{
	Object *u = resolveUnit(actStr(a, 0));
	const RA3ExperienceLevelTemplate *tmpl = (u && TheRA3ExperienceLevelStore)
		? TheRA3ExperienceLevelStore->findByName(actStr(a, 1).str()) : nullptr;
	RA3ExperienceTracker *tracker = (u && tmpl) ? RA3ObjectExtension::experienceTracker(u) : nullptr;
	if (!tracker)
		return;
	const Int levelIdx = std::max(0, std::min(static_cast<Int>(LEVEL_LAST), tmpl->getRank() - 1));
	tracker->setVeterancyLevel(static_cast<VeterancyLevel>(levelIdx), TRUE);
	tracker->setTrainable(FALSE);
}

/// 0x590CE0 (E1): UNIT_GUARD_FOR_SECONDS
void opUnitGuardForSeconds(const RA3ScriptAction *a)
{
	const NamedOrder order(a);
	if (order.ai == nullptr)
		return;
	order.ai->aiGuardPosition(order.unit->getPosition(), GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
	SequentialScript target;
	target.objectID = order.unit->getID();
	setSequenceTimer(target, actInt(a, 1, 0) * LOGICFRAMES_PER_SECOND);
}

/// 0x597690 (E1): UNIT_SPAWN_NAMED_LOCATION_ORIENTATION
void opUnitSpawnNamedLocationOrientation(const RA3ScriptAction *a)
{
	if (a->getNumParameters() < 4 || !a->getParameter(3))
		return;
	if (opParityOn() && nameTaken(actStr(a, 0)))
		return;
	Coord3D pos = {0.0f, 0.0f, 0.0f};
	a->getParameter(3)->getCoord3D(&pos);
	createOnTeamAt(actStr(a, 0), resolveThingTemplate(actStr(a, 1).str()), resolveTeam(actStr(a, 2), TRUE), pos, actReal(a, 4, 0.0f));
}

const std::unordered_map<std::string, CheckedAction> &cc3CheckedActions()
{
	static const std::unordered_map<std::string, CheckedAction> s_cc3Actions = {
		{ "ADD_TO_INTELL_DATABASE", [](const RA3ScriptAction *a) {
			RA3CampaignData5::recordMissionIntelUnlock(actStr(a, 0).str()); } },
		{ "BUILD_TEAM", [](const RA3ScriptAction *a) {		// 0x573580 -> 0x838B50
			TeamPrototype *proto = resolveTeamPrototype(actStr(a, 0));
			if (proto && proto->getControllingPlayer())
				proto->getControllingPlayer()->buildSpecificTeam(proto); } },
		{ "CAMERA_RESTRICT_TO_AREA", [](const RA3ScriptAction *a) {		// 0x530050
			if (TheTacticalView)
				TheTacticalView->restrictCameraToArea(actStr(a, 0)); } },
		{ "DEBUG_MESSAGE_BOX", [](const RA3ScriptAction *a) {		// 0x573DF0
			DEBUG_LOG(("[cc3script] %u %s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u, actStr(a, 0).str())); } },
		{ "DISABLE_OBJECT_SOUND", [](const RA3ScriptAction *a) {		// 0x58D4A0
			if (Object *u = resolveUnit(actStr(a, 0)))
				if (Drawable *d = u->getDrawable())
					d->enableAmbientSoundFromScript(FALSE); } },
		{ "DISABLE_UI_FIXED_ELEMENT", [](const RA3ScriptAction *a) {		// 0x57E1C0
			RA3Tutorial::setDisableHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE); } },
		{ "ENABLE_HOUSE_COLOR", [](const RA3ScriptAction *a) {		// 0x556AA0
			const Bool on = actBool(a, 0);
			for (Object *obj = TheGameLogic ? TheGameLogic->getFirstObject() : nullptr; obj; obj = obj->getNextObject())
				enableHouseColor(obj, on); } },
		{ "ENABLE_OBJECT_SOUND", [](const RA3ScriptAction *a) {		// 0x58D4A0
			if (Object *u = resolveUnit(actStr(a, 0)))
				if (Drawable *d = u->getDrawable())
					d->enableAmbientSoundFromScript(TRUE); } },
		{ "FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE", opFirePowerOnNearestAnyOwner },
		{ "FLASH_UI_FIXED_ELEMENT", [](const RA3ScriptAction *a) {		// 0x57E0F0
			RA3Tutorial::setFlashHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE); } },
		{ "HIDE_MISSION_OBJECTIVE", [](const RA3ScriptAction *a) {		// 0x559EA0
			RA3Tutorial::setObjectiveStatus(objectiveIdOf(a, 0).c_str(), RA3Tutorial::OBJECTIVE_HIDDEN, false); } },
		{ "LINK_MISSION_OBJECTIVE_TO_OBJECT_WITH_PRESENTATION_SETTINGS", [](const RA3ScriptAction *a) {
			opLinkObjectivePresentation(a, FALSE); } },
		{ "LINK_MISSION_OBJECTIVE_TO_WAYPOINT_WITH_PRESENTATION_SETTINGS", [](const RA3ScriptAction *a) {
			opLinkObjectivePresentation(a, TRUE); } },
		{ "MAP_REVEAL_IN_TRIGGER", opMapRevealInTrigger },
		{ "MUSIC_RETURN_TO_MUSIC_SCRIPTING", opNothing },		// 0x5A2B40 default (id=350)
		{ "NAMED_ENTER_NAMED", [](const RA3ScriptAction *a) {		// 0x58EC30
			const NamedOrder order(a);
			Object *target = resolveUnit(actStr(a, 1));
			if (order.ai && target)
			{
				leaveForOwnOrder(order.unit, FALSE);
				order.ai->aiEnter(target, CMD_FROM_SCRIPT);
			} } },
		{ "NAMED_EXIT_ALL", [](const RA3ScriptAction *a) {		// 0x58EC90
			const NamedOrder order(a);
			if (order.ai)
			{
				leaveForOwnOrder(order.unit, FALSE);
				order.ai->aiEvacuate(FALSE, CMD_FROM_SCRIPT);
			} } },
		{ "NAMED_GUARD", [](const RA3ScriptAction *a) {		// 0x58EE80
			const NamedOrder order(a);
			if (order.ai)
			{
				leaveForOwnOrder(order.unit, FALSE);
				order.ai->aiGuardPosition(order.unit->getPosition(), GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
			} } },
		{ "NAMED_SET_HELD", [](const RA3ScriptAction *a) {		// 0x58FBC0
			if (Object *u = resolveUnit(actStr(a, 0)))
				u->setDisabledUntil(DISABLED_HELD, actBool(a, 1) ? FOREVER : NEVER); } },
		{ "NAMED_USE_COMMANDBUTTON_ON_NEAREST_ENEMY_UNIT", opNamedCommandOnNearestEnemy },
		{ "PLAYER_AI_CHANGEECONOMYBUILDER", opNothing },		// 0x583A20 manager 11: no such part
		{ "PLAYER_EXCLUDE_FROM_SCORE_SCREEN", [](const RA3ScriptAction *a) {		// 0x583970 -> 0x838B10
			for (Player *p : playersOf(a, 0))
				p->setListInScoreScreen(FALSE); } },
		{ "PLAY_SPEECH_AS_IF_IT_WAS_AN_EVA_EVENT", opSpeech },		// 0x58F4B0
		{ "PLAY_SPEECH_AS_IF_IT_WAS_AN_EVA_EVENT_WITH_SUBTITLE", opSpeechWithSubtitle },		// 0x58F4B0
		{ "SATELLITE_VIEW_PRESENTATION_FOR_ALL_OBJECTIVES", opNothing },		// 0x5A2B40 default (id=410)
		{ "SATELLITE_VIEW_PRESENTATION_FOR_OBJECTIVE", opNothing },		// 0x5A2B40 default (id=409)
		{ "SET_ATTACK_PRIORITY_THING", opSetAttackPriorityThing },
		{ "SET_BASE_CONSTRUCTION_SPEED", [](const RA3ScriptAction *a) {		// 0x583170 -> 0x838A70
			for (Player *p : playersOf(a, 0))
				p->setTeamDelaySeconds(actInt(a, 1, 0)); } },
		{ "SET_CAMPAIGN_FLAG", [](const RA3ScriptAction *a) {		// 0x556AD0 -> 0x4DAF50
			RA3CampaignData5::setCampaignFlag(actInt(a, 0, -1), actStr(a, 0).str(), actBool(a, 1) != FALSE); } },
		{ "SPEECH_PLAY", [](const RA3ScriptAction *a) {		// 0x597DF0
			if (!playable(actStr(a, 0)))
				return;
			AudioEventRTS sound(actStr(a, 0));
			sound.setIsLogicalAudio(TRUE);
			play(sound, actStr(a, 0), rts::getObservedOrLocalPlayer()); } },
		{ "SWITCH_TO_PRODUCTION_QUEUE_TAB", [](const RA3ScriptAction *a) {		// 0x57E290
			RA3Tutorial::requestProductionQueueTab(actStr(a, 0).str(), actInt(a, 0, -1)); } },
		{ "TEAM_APPLY_ATTACK_PRIORITY_SET", opTeamApplyAttackPrioritySet },
		{ "TEAM_EXECUTE_SEQUENTIAL_SCRIPT_LOOPING", opTeamSequenceLooping },
		{ "TEAM_GAIN_LEVEL", [](const RA3ScriptAction *a) {		// 0x57DF80
			for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
				if (RA3ExperienceTracker *t = m ? RA3ObjectExtension::experienceTracker(m) : nullptr)
					t->gainOneRankDirect(actBool(a, 1)); } },
		{ "TEAM_GIVE_EXPERIENCE_POINTS", [](const RA3ScriptAction *a) {		// 0x57D0E0 -> 0x4D5220
			for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
				if (RA3ExperienceTracker *t = m ? RA3ObjectExtension::experienceTracker(m) : nullptr)
					t->addExperiencePoints(actInt(a, 1, 0), TRUE); } },
		{ "TEAM_GUARD", [](const RA3ScriptAction *a) {		// 0x57A8C0
			for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
				if (m && !m->isDestroyed())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiGuardPosition(m->getPosition(), GUARDMODE_NORMAL, CMD_FROM_SCRIPT); } },
		{ "TEAM_GUARD_FOR_FRAMECOUNT", [](const RA3ScriptAction *a) { opTeamIdleFor(a, FALSE); } },		// 0x57BC30 (a4=0)
		{ "TEAM_GUARD_NEAREST_KINDOF", opTeamGuardNearestKindOf },
		{ "TEAM_GUARD_POSITION", opTeamGuardPosition },
		{ "TEAM_GUARD_TEAM", opTeamGuardTeam },
		{ "TEAM_HARVEST", opTeamHarvest },
		{ "TEAM_MOVE_TO_NEAREST_OBJECT_OF_KINDOF", opTeamMoveToNearestKindAnyOwner },
		{ "TEAM_PANIC", opTeamPanic },
		{ "TEAM_WANDER_IN_PLACE", opTeamWanderInPlace },
		{ "UNIT_GIVE_EXPERIENCE_LEVEL", opUnitGiveExperienceLevel },
		{ "UNIT_GUARD_FOR_SECONDS", opUnitGuardForSeconds },
		{ "UNIT_SPAWN_NAMED_LOCATION_ORIENTATION", opUnitSpawnNamedLocationOrientation },
		{ "VICTORY", [](const RA3ScriptAction *) {		// 0x5595D0
			opDisableInput(nullptr);
			if (TheEva != nullptr)
				TheEva->setEvaEnabled(FALSE);
			Lent::missionWon(0); } },
	};
	return s_cc3Actions;
}

// ---- SAGE 2.0 actions verified in KW 1.02 IDA (kw_1.02.game.i64 E1/E2; gated strictly to Game::KanesWrath)

/// KW 1.02 0x00562E38 case 24 -> 0x00561E38 (E1): CREATE_OBJECT (OBJECT_TYPE, TEAM, COORD3D, REAL angle)
void opKwCreateObject(const RA3ScriptAction *a)
{
	if (a->getNumParameters() < 3 || !a->getParameter(2))
		return;
	Coord3D pos = {0.0f, 0.0f, 0.0f};
	a->getParameter(2)->getCoord3D(&pos);
	createOnTeamAt(AsciiString::TheEmptyString, resolveThingTemplate(actStr(a, 0).str()), resolveTeam(actStr(a, 1), TRUE), pos, actReal(a, 3, 0.0f));
}

/// KW 1.02 0x00562E38 case 198 -> 0x005576C3(..., 0) -> 0x00538054 (E1): UNIT_GUARD_FOR_FRAMECOUNT
void opKwUnitGuardForFrameCount(const RA3ScriptAction *a)
{
	const NamedOrder order(a);
	if (order.ai == nullptr)
		return;
	order.ai->aiGuardPosition(order.unit->getPosition(), GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
	SequentialScript target;
	target.objectID = order.unit->getID();
	setSequenceTimer(target, actInt(a, 1, 0));
}

/// KW 1.02 0x0054FE30 (E1): TEAM_GIVE_EXPERIENCE_LEVEL (TEAM, EXPERIENCE_LEVEL_TEMPLATE)
void opKwTeamGiveExperienceLevel(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const RA3ExperienceLevelTemplate *tmpl = (team && TheRA3ExperienceLevelStore)
		? TheRA3ExperienceLevelStore->findByName(actStr(a, 1).str()) : nullptr;
	if (!tmpl)
		return;
	const Int levelIdx = std::max(0, std::min(static_cast<Int>(LEVEL_LAST), tmpl->getRank() - 1));
	for (Object *m : membersOf(team))
	{
		RA3ExperienceTracker *tracker = m ? RA3ObjectExtension::experienceTracker(m) : nullptr;
		if (!tracker)
			continue;
		tracker->setVeterancyLevel(static_cast<VeterancyLevel>(levelIdx), TRUE);
		tracker->setTrainable(FALSE);
	}
}

/// KW 1.02 0x00547F22 -> 0x00670B72(8, !enabled) -> 0x0041B03A (E1): GLOBAL_SET_STEALTH_ENABLED
void opKwGlobalSetStealthEnabled(const RA3ScriptAction *a)
{
	const Bool unstealthed = !actBool(a, 0);
	for (Object *obj = TheGameLogic ? TheGameLogic->getFirstObject() : nullptr; obj; obj = obj->getNextObject())
	{
		if (objectMatchesKindOfName(obj, "INFANTRY") ||
		    objectMatchesKindOfName(obj, "AIRCRAFT") ||
		    objectMatchesKindOfName(obj, "VEHICLE"))
		{
			obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNSTEALTHED, unstealthed);
		}
	}
}

const std::unordered_map<std::string, CheckedAction> &kwCheckedActions()
{
	static const std::unordered_map<std::string, CheckedAction> s_kwActions = {
		{ "CREATE_OBJECT", opKwCreateObject },
		{ "DEBUG_STRING", [](const RA3ScriptAction *a) {		// KW 1.02 0x0053C46D (E1)
			DEBUG_LOG(("[kwscript] %u %s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u, actStr(a, 0).str())); } },
		{ "DISABLE_UI_PLAYER_POWER_BUTTON", [](const RA3ScriptAction *a) {		// KW 1.02 0x0053EF05 (E1)
			RA3Tutorial::setDisablePowerButton(actStr(a, 0).str(), actBool(a, 1) != FALSE); } },
		{ "GLOBAL_SET_STEALTH_ENABLED", opKwGlobalSetStealthEnabled },
		{ "MUSIC_PLAY_TRACK_FINITE_TIMES_AND_NOTIFY", [](const RA3ScriptAction *a) {		// KW 1.02 0x0053EA15 (E1)
			opMusicTrack(a, actBool(a, 2), actBool(a, 3)); } },
		{ "MUSIC_PLAY_TRACK_FINITE_TIMES_AS_SPECIAL_END_OF_LEVEL_MUSIC", [](const RA3ScriptAction *a) {		// KW 1.02 0x0053EA15 (E1)
			RA3AudioSettings4::setDynamicSystemEnabled(FALSE);
			opMusicTrack(a, actBool(a, 2), actBool(a, 3)); } },
		{ "MUSIC_TURN_OFF_MUSIC_SCRIPTING", [](const RA3ScriptAction *a) {		// KW 1.02 0x0051DA9A (E1)
			RA3AudioSettings4::setDynamicSystemEnabled(!actBool(a, 0)); } },
		{ "NAMED_FIRE_SPECIAL_POWER", [](const RA3ScriptAction *a) {		// KW 1.02 0x00556746 (E1)
			const Object *u = resolveUnit(actStr(a, 0));
			const RA3SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
			if (u && sp)
				if (RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule(u, sp))
					power->doSpecialPower(COMMAND_FIRED_BY_SCRIPT); } },
		{ "REMOVE_PLAYER_UPGRADE", [](const RA3ScriptAction *a) {		// KW 1.02 0x00562E38 case 668 -> 0x00542986 (E1: parm 0=UPGRADE, parm 1=SIDE)
			const RA3UpgradeTemplate *upgrade = resolveUpgradeTemplate(actStr(a, 0).str());
			if (upgrade && upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
				for (Player *p : playersOf(a, 1))
					if (RA3Player *rp = RA3Player::of(p))
						rp->removeRA3Upgrade(upgrade); } },
		{ "SET_COUNTER_TO_CLIENT_RANDOM_VALUE", opNothing },		// KW 1.02 0x00562E38 default: 1:1 original no-op (E1)
		{ "SET_IGNORE_SKIRMISH_VICTORY_CONDITIONS", [](const RA3ScriptAction *a) {		// KW 1.02 0x0051E030 + 0x0053AAAD (E1)
			state().hasIgnoreSkirmishVictoryOverride = TRUE;
			state().ignoreSkirmishVictory = (actBool(a, 0) != FALSE); } },
		{ "SET_LOGIC_FOG_STATE", opNothing },		// KW 1.02 0x0051DF2C (E1: display fog toggle on metagameworld; 0 uses in tactical/SP maps)
		{ "TEAM_GIVE_EXPERIENCE_LEVEL", opKwTeamGiveExperienceLevel },
		{ "TEAM_SET_AI_RECRUITABLE_FLAG", [](const RA3ScriptAction *a) {		// KW 1.02 0x0054EC2F (E1)
			if (Team *team = resolveTeam(actStr(a, 0)))
				team->setRecruitable(actBool(a, 1)); } },
		{ "UNIT_GUARD_FOR_FRAMECOUNT", opKwUnitGuardForFrameCount },
	};
	return s_kwActions;
}

Bool runCheckedAction(const RA3ScriptAction *a)
{
	if (!opsOn())
		return FALSE;
	// GGC_RA3_SCRIPT_SEQ_OLD=1: the older sequences are told by the older action what to wait for
	static const std::set<std::string> s_waitedFor = {
		"MOVE_NAMED_UNIT_TO", "ATTACK_MOVE_NAMED_UNIT_TO", "NAMED_STOP", "NAMED_FOLLOW_WAYPOINTS", "NAMED_FOLLOW_WAYPOINTS_EXACT",
		"NAMED_EXIT_BUILDING", "UNIT_IDLE_FOR_FRAMECOUNT", "UNIT_IDLE_FOR_SECONDS", "TEAM_IDLE_FOR_FRAMECOUNT", "TEAM_IDLE_FOR_SECONDS",
		"TEAM_GUARD_FOR_SECONDS", "TEAM_GUARD_FOR_FRAMECOUNT", "UNIT_GUARD_FOR_SECONDS", "UNIT_GUARD_FOR_FRAMECOUNT" };
	if (!sequenceOn() && s_waitedFor.count(a->getRA3Name().str()) != 0)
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
	if (it != checkedActions().end())
	{
		it->second(a);
		return TRUE;
	}
	if (Sage::tiberiumCampaignMissionsOn())
	{
		const auto cc3It = cc3CheckedActions().find(a->getRA3Name().str());
		if (cc3It != cc3CheckedActions().end())
		{
			cc3It->second(a);
			return TRUE;
		}
	}
	if (Sage::kwCampaignMissionsOn())
	{
		if (Sage::kwMetaGameAIScriptOn() && KWMetaGame::TheKWMetaGameLogic().executeScriptAction(a->getRA3Name().str(), a))
			return TRUE;
		const auto kwIt = kwCheckedActions().find(a->getRA3Name().str());
		if (kwIt != kwCheckedActions().end())
		{
			kwIt->second(a);
			return TRUE;
		}
	}
	return FALSE;
}
