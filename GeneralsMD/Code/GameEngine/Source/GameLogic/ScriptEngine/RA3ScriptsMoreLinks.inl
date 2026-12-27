// RA3ScriptsMoreLinks.inl -- what RA3Scripts.cpp lends to RA3ScriptsMore.cpp (RA3ScriptsMore.h). Included by RA3Scripts.cpp, once, behind its
// own helpers.

namespace Lent
{

std::vector<Player *> players(const AsciiString &name)
{
	std::vector<Player *> named;
	resolveTargetPlayers(name, named);
	named.erase(std::remove(named.begin(), named.end(), static_cast<Player *>(nullptr)), named.end());
	return named;
}

Player *player(const AsciiString &name) { return resolvePlayer(name); }
Team *team(const AsciiString &name) { return resolveTeam(name); }
Object *unit(const AsciiString &name) { return resolveUnit(name); }
Object *unitOrRemains(const AsciiString &name) { return RA3Scripts::unitOrRemains(name); }
PolygonTrigger *area(const AsciiString &name) { return resolveTriggerArea(name); }
const ThingTemplate *type(const AsciiString &name) { return resolveThingTemplate(name.str()); }
const RA3PlayerTech *tech(const AsciiString &name) { return resolvePlayerTech(name.str()); }
const RA3SpecialPowerTemplate *power(const AsciiString &name) { return resolveSpecialPowerTemplate(name.str()); }
void setCounter(const AsciiString &name, Int value) { state().counters[variableKey(name)].value = value; }

Int kills(const Player *killer, const AsciiString &typeOrList)
{
	const auto of = state().killedTypesByPlayer.find(killer->getPlayerIndex());
	if (of == state().killedTypesByPlayer.end())
		return 0;
	const auto count = [&of](const std::string &type)
	{
		const auto has = of->second.find(type);
		return has != of->second.end() ? has->second : 0;
	};
	if (!isObjectListName(typeOrList))
		return count(RA3Tutorial::normalizeName(typeOrList.str()));
	const auto list = state().objectLists.find(toLowerStr(typeOrList.str()));
	Int all = 0;
	if (list != state().objectLists.end())
		for (const std::string &type : list->second)
			all += count(type);
	return all;
}

UnsignedInt events(const Player *player)
{
	const auto has = state().scriptEvents.find(player->getPlayerIndex());
	return has != state().scriptEvents.end() ? has->second : 0;
}

void leaveForOrder(Object *unit) { leaveForOwnOrder(unit, TRUE); }
void disableInput() { opDisableInput(nullptr); }

void missionWon(Int framesToEnd)
{
	MapScriptState &st = state();
	st.scriptResult = "victory";
	if (RA3CampaignData5::campaignMissionR3On())
		RA3CampaignData5::notifyMissionVictory();
	if (RA3Tutorial::isActive() && RA3Tutorial::state().lesson >= 1)
		RA3Tutorial::setLessonCompleted(RA3Tutorial::state().lesson, true, false);
	if (framesToEnd > 0)
	{
		st.pendingExitFrame = TheGameLogic->getFrame() + framesToEnd;
		st.scriptsStopped = TRUE;
	}
}

void lockCameraScroll(Bool locked) { state().cameraScrollLocked = locked; }
void lockCamera(Bool locked) { state().cameraLocked = locked; }
void teamNeedsGate(const Team *team, const Object *gate, Bool needed) { setTeamNeedsGate(team->getID(), gate->getID(), needed); }
void markRadar(const Coord3D &at, Int kind) { radarEvent(at, kind); }
void noteBeacon(const Player *player) { state().activeAIBeacons[player->getPlayerIndex()] = 1; }
Bool checked() { return opsOn(); }

}
