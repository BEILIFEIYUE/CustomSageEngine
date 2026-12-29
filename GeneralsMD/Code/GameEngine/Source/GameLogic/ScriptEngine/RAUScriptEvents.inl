// RAUScriptEvents.inl -- the scripts of a Red Alert 3 Uprising map that wait for an event instead of being asked every frame
// (ra3ep1_1.0.game). A script of the map format's version 5 and up names its event (0x59F950); the script engine lists those
// of a map (0x5BB540), leaves them out of the frame's scripts (0x57C550) and runs them where the event happens (0x5AD9A0).
//
// Included by RA3Scripts.cpp, once, behind TeamContext. GGC_RAU_SCRIPTS_OLD=1: asked every frame, as Red Alert 3's.

/// 0x5BB540: the scripts of a list and its groups that wait for the event, whatever their groups' marks say
void eventScriptsIn(RA3Script *first, RA3ScriptGroup *groups, Int event, std::vector<RA3Script *> &out)
{
	for (RA3Script *s = first; s; s = s->getNext())
		if (s->getEvent() == event)
			out.push_back(s);
	for (RA3ScriptGroup *g = groups; g; g = g->getNext())
		eventScriptsIn(g->getScript(), g->getFirstChildGroup(), event, out);
}

/// 0x5AD9A0: <This Object> the one it happened to, <This Player> its player; no delay between two runs. What was running
/// before has neither any more afterwards, as in the original.
void postEvent(Object *obj, Int event)
{
	MapScriptState &st = state();
	if (!obj || !st.hasRA3 || st.scriptsStopped || !rauScriptsOn() || !TheGameLogic || !ThePlayerList)
		return;
	const Int sides = static_cast<Int>(st.sideScripts.size());
	for (Int i = 0; i < sides; ++i)
	{
		RA3ScriptList *sl = sideScriptList(i);
		if (!sl)
			continue;
		std::vector<RA3Script *> scripts;
		eventScriptsIn(sl->getScript(), sl->getScriptGroup(), event, scripts);
		for (RA3Script *s : scripts)
		{
			const ScopeOfNames scope(sideName(i));
			st.callingObject = obj->getID();
			st.currentSidePlayer = obj->getControllingPlayer();
			s->m_delaySeconds = 0;
			if (rauParityOn())
			{
				s->m_delaySecondsReal = 0.0f;
				s->m_nextEvalFrame = 0;
			}
			trace("event", st.scope, s->getName(), event);
			runScript(s);
			st.callingObject = INVALID_ID;
			st.currentSidePlayer = nullptr;
		}
	}
}

/// 0x5AF1F0, 0x5AF300, 0x5AEC70: a subroutine for one object
void runScriptForObject(const AsciiString &scriptName, Object *obj, Team *team)
{
	MapScriptState &st = state();
	Player *const player = st.currentSidePlayer;
	Team *const callingTeam = st.callingTeam;
	st.callingObject = obj->getID();
	st.callingTeam = team;
	st.conditionTeam = TEAM_ID_INVALID;
	st.currentSidePlayer = team ? team->getControllingPlayer() : nullptr;
	callSubroutine(scriptName);
	st.currentSidePlayer = player;
	st.callingTeam = callingTeam;
	st.callingObject = INVALID_ID;
}

/// 0x5A2E30: a sequential script does not wait before an EVALUATE_SCRIPT whose script's conditions hold, nor behind one
Bool evaluatesNow(const SequentialScript &run, Player *player)
{
	enum { EVALUATE_SCRIPT = 584 };
	if (!rauScriptsOn())
		return FALSE;
	const RA3ScriptAction *at = run.script->getAction();
	for (Int k = run.instruction; at && k > 0; --k)
		at = at->getNext();
	if (!at)
		return FALSE;
	if (at->getTemplateId() == EVALUATE_SCRIPT)
		return TRUE;
	const RA3ScriptAction *next = at->getNext();
	if (!next || next->getTemplateId() != EVALUATE_SCRIPT)
		return FALSE;
	MapScriptState &st = state();
	Player *const before = st.currentSidePlayer;
	st.currentSidePlayer = player;
	const ScopeOfNames scope(run.owner);
	FoundScript found = findScoped(actStr(next, 0));
	if (!found.script && rauParityOn() && strchr(actStr(next, 0).str(), '/') == nullptr && !run.owner.empty())
	{
		// (ra3ep1 0x5A2E30 -> 0x59F8D0, fallback 0x594710 in root/neutral scope "")
		const ScopeOfNames neutralScope("");
		found = findScoped(actStr(next, 0));
	}
	const Bool holds = found.script && evaluateScriptOrConditions(found.script);
	st.currentSidePlayer = before;
	return holds;
}
