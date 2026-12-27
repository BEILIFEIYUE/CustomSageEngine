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

// RA3ScriptsOld.inl -- part of RA3Scripts.cpp: what only the switches still reach.
//
// How the names in a script were looked up before 12-25 (GGC_RA3_SCRIPT_NAMES_OLD=1): the case did not count, a player's prefix could be left
// out or be wrong, Player1 was Player_1, the dead had no names.

PolygonTrigger *resolveTriggerAreaOld(const AsciiString &areaName)
{
	if (areaName.isEmpty())
		return nullptr;
	if (!state().areaRefs.empty())
	{
		const auto ref = state().areaRefs.find(normalizeScriptKey(areaName));
		if (ref != state().areaRefs.end())
			return PolygonTrigger::getPolygonTriggerByName(ref->second);
	}
	if (PolygonTrigger *t = PolygonTrigger::getPolygonTriggerByName(areaName))
		return t;
	for (PolygonTrigger *p = PolygonTrigger::getFirstPolygonTrigger(); p; p = p->getNext())
		if (p->getTriggerName().compareNoCase(areaName.str()) == 0)
			return p;
	return nullptr;
}

Player *resolvePlayerOld(const AsciiString &rawName)
{
	if (!ThePlayerList)
		return nullptr;
	MapScriptState &st = state();
	if (rawName.isEmpty() || rawName.compareNoCase("<This Player>") == 0)
		return st.currentSidePlayer ? st.currentSidePlayer : ThePlayerList->getLocalPlayer();
	if (rawName.compareNoCase("<Local Player>") == 0 || rawName.compareNoCase("<1st Human Player>") == 0)
		return ThePlayerList->getLocalPlayer();
	if (rawName.compareNoCase("<This Player's Enemy>") == 0
	    || (RA3CampaignData5::campaignMissionR3On()
	        && (rawName.compareNoCase("<This Player's Enemies>") == 0 || rawName.compareNoCase("<1st Human Player's Enemies>") == 0)))
	{
		Player *me = (rawName.compareNoCase("<1st Human Player's Enemies>") == 0)
			? ThePlayerList->getLocalPlayer()
			: (st.currentSidePlayer ? st.currentSidePlayer : ThePlayerList->getLocalPlayer());
		if (me)
		{
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *other = ThePlayerList->getNthPlayer(i);
				if (other && other != me && other->getDefaultTeam() && me->getRelationship(other->getDefaultTeam()) == ENEMIES)
					return other;
			}
		}
		return ThePlayerList->getLocalPlayer();
	}

	if (TheNameKeyGenerator)
	{
		const NameKeyType key = TheNameKeyGenerator->nameToKey(rawName);
		if (Player *p = ThePlayerList->findPlayerWithNameKey(key))
			return p;
	}

	if (TheSidesList)
	{
		for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
		{
			SidesInfo *si = TheSidesList->getSideInfo(i);
			if (!si)
				continue;
			const AsciiString pn = si->getDict()->getAsciiString(TheKey_playerName);
			if (pn.compareNoCase(rawName.str()) == 0)
			{
				if (TheNameKeyGenerator)
					if (Player *p = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(pn)))
						return p;
				return ThePlayerList->getNthPlayer(i);
			}
		}
	}

	// Alias Player_1 <-> Player1 across official RA3 tutorial maps
	if (rawName.compareNoCase("Player_1") == 0 || rawName.compareNoCase("Player1") == 0)
	{
		const char *alt = (rawName.compareNoCase("Player_1") == 0) ? "Player1" : "Player_1";
		if (TheNameKeyGenerator)
			if (Player *p = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(AsciiString(alt))))
				return p;
		return ThePlayerList->getLocalPlayer();
	}

	return nullptr;
}

void resolveTargetPlayersOld(const AsciiString &rawName, std::vector<Player *> &out)
{
	out.clear();
	if (!ThePlayerList)
		return;
	if (rawName.compareNoCase("<All Players>") == 0)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (Player *p = ThePlayerList->getNthPlayer(i))
				out.push_back(p);
		return;
	}
	if (rawName.compareNoCase("<All Human Players>") == 0)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (Player *p = ThePlayerList->getNthPlayer(i))
				if (p->getPlayerType() == PLAYER_HUMAN)
					out.push_back(p);
		if (out.empty() && ThePlayerList->getLocalPlayer())
			out.push_back(ThePlayerList->getLocalPlayer());
		return;
	}
	if (rawName.compareNoCase("<All Computer Players>") == 0)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (Player *p = ThePlayerList->getNthPlayer(i))
				if (p->getPlayerType() == PLAYER_COMPUTER)
					out.push_back(p);
		return;
	}
	if (RA3CampaignData5::campaignMissionR3On())
	{
		auto firstHumanPlayer = [&]() -> Player *
		{
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				if (Player *p = ThePlayerList->getNthPlayer(i))
					if (p->getPlayerType() == PLAYER_HUMAN)
						return p;
			return ThePlayerList->getLocalPlayer();
		};
		if (rawName.compareNoCase("<1st Human Player's Allies incl Self>") == 0
		    || rawName.compareNoCase("<1st Human Player's Allies>") == 0)
		{
			const bool inclSelf = (rawName.compareNoCase("<1st Human Player's Allies incl Self>") == 0);
			if (Player *hp = firstHumanPlayer())
			{
				for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				{
					Player *other = ThePlayerList->getNthPlayer(i);
					if (!other)
						continue;
					if (other == hp)
					{
						if (inclSelf)
							out.push_back(other);
					}
					else if (other->getDefaultTeam() && hp->getRelationship(other->getDefaultTeam()) == ALLIES)
					{
						out.push_back(other);
					}
				}
			}
			return;
		}
		if (rawName.compareNoCase("<This Player's Enemies>") == 0
		    || rawName.compareNoCase("<1st Human Player's Enemies>") == 0)
		{
			const MapScriptState &st = state();
			Player *refP = (rawName.compareNoCase("<1st Human Player's Enemies>") == 0)
				? firstHumanPlayer()
				: (st.currentSidePlayer ? st.currentSidePlayer : ThePlayerList->getLocalPlayer());
			if (refP)
			{
				for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				{
					Player *other = ThePlayerList->getNthPlayer(i);
					if (other && other != refP && other->getDefaultTeam() && refP->getRelationship(other->getDefaultTeam()) == ENEMIES)
						out.push_back(other);
				}
			}
			return;
		}
	}
	if (Player *p = resolvePlayerOld(rawName))
		out.push_back(p);
}

/// the living object of a name
Object *findObjectByNameOld(const char *wanted)
{
	if (!wanted || !*wanted || !TheGameLogic)
		return nullptr;
	MapScriptState &st = state();
	const std::string key = toLowerStr(wanted);
	const ObjectID created = TheGameLogic->getObjectIDCounter();
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int pass = 0; pass < 2; ++pass)
	{
		if (st.nameIndexCounter != created || st.nameIndexFrame != now)
		{
			st.nameIndex.clear();
			const auto add = [&st](const Object *obj)
			{
				if (obj && !obj->isEffectivelyDead() && obj->getName().isNotEmpty())
				{
					const std::string name = toLowerStr(obj->getName().str());
					st.nameIndex.emplace(name, obj->getID());
					st.namesSeen.insert(name);
				}
			};
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				add(obj);
				if (ContainModuleInterface *cm = obj->getContain())
					if (const ContainedItemsList *items = cm->getContainedItemsList())
						for (Object *sub : *items)
							add(sub);
			}
			st.nameIndexCounter = created;
			st.nameIndexFrame = now;
		}
		const auto it = st.nameIndex.find(key);
		if (it == st.nameIndex.end())
			return nullptr;
		Object *obj = TheGameLogic->findObjectByID(it->second);
		if (obj && !obj->isEffectivelyDead() && obj->getName().compareNoCase(wanted) == 0)
			return obj;
		st.nameIndexCounter = INVALID_ID;	// died or renamed since: another may have the name
	}
	return nullptr;
}

Object *resolveUnitOld(const AsciiString &rawName)
{
	if (rawName.isEmpty() || !TheGameLogic)
		return nullptr;
	MapScriptState &st = state();
	if (rawName.compareNoCase("<This Object>") == 0)
	{
		if (st.callingObject != INVALID_ID)
			return TheGameLogic->findObjectByID(st.callingObject);
		if (sequenceOn())
			return st.conditionObject != INVALID_ID ? TheGameLogic->findObjectByID(st.conditionObject) : nullptr;
		if (st.currentSeqUnitName.isNotEmpty() && st.currentSeqUnitName.compareNoCase("<This Object>") != 0)
			return resolveUnitOld(st.currentSeqUnitName);
		return nullptr;
	}

	auto tryLookup = [&](const char *str) -> Object *
	{
		if (!str || !*str)
			return nullptr;
		const std::string key = normalizeScriptKey(str);
		auto it = st.unitRefs.find(key);
		if (it != st.unitRefs.end())
		{
			Object *refObj = TheGameLogic->findObjectByID(it->second);
			if (refObj && !refObj->isEffectivelyDead())
				return refObj;
		}
		return findObjectByNameOld(str);
	};

	if (Object *found = tryLookup(rawName.str()))
		return found;

	// Strip optional "Player_1/" or "<Side>/" prefix (e.g. "Player_1/UNIT - Initial Miner")
	const char *slash = strchr(rawName.str(), '/');
	if (slash && slash[1] != '\0')
		if (Object *found = tryLookup(slash + 1))
			return found;

	return nullptr;
}

TeamPrototype *resolveTeamPrototypeOld(const AsciiString &rawName)
{
	if (rawName.isEmpty() || !TheTeamFactory)
		return nullptr;
	if (TeamPrototype *tp = TheTeamFactory->findTeamPrototype(rawName))
		return tp;

	MapScriptState &st = state();
	if (st.currentSidePlayer && strchr(rawName.str(), '/') == nullptr && TheSidesList)
	{
		for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
		{
			SidesInfo *si = TheSidesList->getSideInfo(i);
			if (!si)
				continue;
			const AsciiString pn = si->getDict()->getAsciiString(TheKey_playerName);
			if (pn.isNotEmpty() && resolvePlayerOld(pn) == st.currentSidePlayer)
			{
				AsciiString qual = pn;
				qual.concat('/');
				qual.concat(rawName);
				if (TeamPrototype *tp = TheTeamFactory->findTeamPrototype(qual))
					return tp;
			}
		}
	}

	const std::string low = toLowerStr(rawName.str());
	const char *slash = strchr(rawName.str(), '/');
	const std::string bareLow = (slash && slash[1] != '\0') ? toLowerStr(slash + 1) : low;
	std::string altLow;
	if (low.compare(0, 9, "player_1/") == 0)
		altLow = "player1/" + low.substr(9);
	else if (low.compare(0, 8, "player1/") == 0)
		altLow = "player_1/" + low.substr(8);

	if (ThePlayerList)
	{
		TeamPrototype *bareMatch = nullptr;
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (!p || !p->getPlayerTeams())
				continue;
			for (TeamPrototype *proto : *p->getPlayerTeams())
			{
				if (!proto)
					continue;
				const std::string pLow = toLowerStr(proto->getName().str());
				if (pLow == low || (!altLow.empty() && pLow == altLow))
					return proto;
				const size_t pSlash = pLow.find('/');
				const std::string pBare = (pSlash != std::string::npos) ? pLow.substr(pSlash + 1) : pLow;
				if (!bareLow.empty() && pBare == bareLow)
				{
					if (p == st.currentSidePlayer)
						return proto;
					if (!bareMatch)
						bareMatch = proto;
				}
			}
		}
		if (bareMatch)
			return bareMatch;
	}
	return nullptr;
}

Team *resolveTeamOld(const AsciiString &rawName)
{
	if (rawName.isEmpty() || !TheTeamFactory)
		return nullptr;
	MapScriptState &st = state();
	Team *const conditionTeam = st.conditionTeam != TEAM_ID_INVALID ? TheTeamFactory->findTeamByID(st.conditionTeam) : nullptr;
	if (teamScriptsOn() || sequenceOn())
	{
		// 0x573F90: the team a script was called for, then the one a sequential script runs on; also for their names, so
		// that a team with several instances means the one at hand
		if (rawName.compareNoCase("<This Team>") == 0)
			return st.callingTeam ? st.callingTeam : conditionTeam;
		std::string owner, name;
		splitName(rawName.str(), owner, name);
		for (Team *t : { st.callingTeam, conditionTeam })
			if (t && name == t->getName().str() && owner == nameOfPlayer(t->getControllingPlayer()))
				return t;
	}
	if (rawName.compareNoCase("<This Team>") == 0)
	{
		if (st.currentSeqTeam)
			return st.currentSeqTeam;
		if (st.currentSeqUnitName.isNotEmpty() && st.currentSeqUnitName.compareNoCase("<This Team>") != 0)
		{
			if (Team *t = resolveTeamOld(st.currentSeqUnitName))
				return t;
			if (Object *u = resolveUnitOld(st.currentSeqUnitName))
				if (u->getTeam())
					return u->getTeam();
		}
		return st.currentSidePlayer ? st.currentSidePlayer->getDefaultTeam() : nullptr;
	}
	if (Team *t = TheTeamFactory->findTeam(rawName))
		return t;
	if (TeamPrototype *proto = resolveTeamPrototypeOld(rawName))
		return TheTeamFactory->findTeam(proto->getName());
	return nullptr;
}

Bool isUnitSelectedByLocalPlayer(const Object *obj)
{
	if (!obj || obj->isEffectivelyDead())
		return FALSE;
	if (const Drawable *d = obj->getDrawable())
		if (d->isSelected())
			return TRUE;
	Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (RA3GroupOrders::withoutGroups() && RA3Player::of(local))
	{
		const std::vector<ObjectID> ids = RA3Player::of(local)->getSelectedIDs();
		if (std::find(ids.begin(), ids.end(), obj->getID()) != ids.end())
			return TRUE;
	}
	else if (local && TheAI)
	{
		AIGroupPtr grp = TheAI->createGroup();
		if (grp)
		{
			local->getCurrentSelectionAsAIGroup(grp);
			const Bool inGrp = grp->isMember(const_cast<Object *>(obj));
#if RETAIL_COMPATIBLE_AIGROUP
			TheAI->destroyGroup(grp);
#else
			grp->removeAll();
#endif
			if (inGrp)
				return TRUE;
		}
	}
	return FALSE;
}

void setScriptOrGroupEnabledRecursive(RA3ScriptGroup *grpHead, const std::string &targetKey, bool enable)
{
	for (RA3ScriptGroup *g = grpHead; g; g = g->getNext())
	{
		if (normalizeScriptKey(g->getName()) == targetKey)
			g->setActive(enable);
		for (RA3Script *s = g->getScript(); s; s = s->getNext())
		{
			if (normalizeScriptKey(s->getName()) == targetKey)
			{
				s->setActive(enable);
				if (enable && !firstEvalOn())
					s->m_nextEvalFrame = 0;
			}
		}
		if (g->getFirstChildGroup())
			setScriptOrGroupEnabledRecursive(g->getFirstChildGroup(), targetKey, enable);
	}
}
