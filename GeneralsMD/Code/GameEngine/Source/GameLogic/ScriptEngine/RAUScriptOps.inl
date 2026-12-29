// RAUScriptOps.inl -- the script actions only Red Alert 3 Uprising has (ra3ep1_1.0.game; the addresses are its handlers).
//
// Included by RA3Scripts.cpp, once, behind RA3ScriptOps.inl, whose helpers it uses. executeSingleRA3Action asks runRauAction
// for a map of Uprising's. GGC_RAU_SCRIPTS_OLD=1: none of these. EVALUATE_SCRIPT (584) does nothing by itself (0x5BA3B2);
// advanceSequences looks at it (evaluatesNow, RAUScriptEvents.inl).
//
// Not here, for what they do is not known well enough: OVERRIDE_GLOBAL_TERRAIN_HEIGHT (596:
// TheTerrainVisual's 0x5CE300) puts the height into all of a height map of its own, the map's kept beside it (+0x4C), and who
// reads that one was not found; AUDIO_SET_SOUNDEFFECTS_SLIDER_FADEABLE (598 .. 602: TheAudio's 0x504540) is only a mark by the
// kind of sound for a fade (AUDIO_FADE_VOLUME, a script Red Alert 3 has too, which we have not got).

// ---- references

/// 0x594290: a reference to nothing is one too
void setReference(const RA3ScriptAction *a, const Object *obj)
{
	setUnitReference(actStr(a, 0), obj);
}

/// 0x59B3D0: what the last script list made (0x5A1970; 0x57C550 forgets it after every list); nothing when there is none
void opReferenceToLastCreated(const RA3ScriptAction *a)
{
	if (const Object *obj = TheGameLogic->findObjectByID(state().lastCreated))
		setReference(a, obj);
}

/// 0x59B460
void opReferenceToRandomMember(const RA3ScriptAction *a)
{
	const std::vector<Object *> members = membersOf(resolveTeam(actStr(a, 1)));
	setReference(a, members.empty() ? nullptr : members[static_cast<size_t>(GameLogicRandomValue(0, static_cast<Int>(members.size()) - 1))]);
}

/// 0x59B4E0: none there: the reference stays
void opReferenceToFirstMemberInArea(const RA3ScriptAction *a)
{
	const PolygonTrigger *area = resolveTriggerArea(actStr(a, 2));
	if (!area)
		return;
	for (const Object *m : membersOf(resolveTeam(actStr(a, 1))))
		if (m->isInside(area))
		{
			setReference(a, m);
			return;
		}
}

/// 0x5A5EB0, 0x5A2BD0: another name for an area, asked before the areas' own (0x589220)
void opAreaReference(const RA3ScriptAction *a)
{
	if (const PolygonTrigger *area = resolveTriggerArea(actStr(a, 1)))
	{
		if (rauParityOn())
		{
			state().areaRefs[referenceKey(state().scope, actStr(a, 0))] = area->getTriggerName();
		}
		else
		{
			state().areaRefs[normalizeScriptKey(actStr(a, 0))] = area->getTriggerName();
		}
	}
}

// ---- units

/// 0x597380
void opMoveNamedToNamed(const RA3ScriptAction *a)
{
	Object *u = unitOrRemains(actStr(a, 0));
	const Object *target = unitOrRemains(actStr(a, 1));
	AIUpdateInterface *ai = u && target ? u->getAIUpdateInterface() : nullptr;
	if (!ai)
		return;
	u->leaveGroup();
	if (actBool(a, 2))
		ai->aiAttackMoveToPosition(target->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
	else
		ai->aiMoveToPosition(target->getPosition(), CMD_FROM_SCRIPT);
}

/// 0x597130: each member by itself, all to the same place
void opMoveTeamToNamed(const RA3ScriptAction *a)
{
	Team *team = resolveTeam(actStr(a, 0));
	const Object *target = unitOrRemains(actStr(a, 1));
	if (!team || !target)
		return;
	const Coord3D place = *target->getPosition();
	for (Object *m : membersOf(team))
		if (AIUpdateInterface *ai = m->getAIUpdateInterface())
			ai->aiMoveToPosition(&place, CMD_FROM_SCRIPT);
}

/// 0x5A5820: as CREATE_UNNAMED_ON_TEAM_AT_WAYPOINT (0x5A1970), where the object is
void opCreateAtNamed(const RA3ScriptAction *a)
{
	if (const Object *at = unitOrRemains(actStr(a, 2)))
		createOnTeamAt(AsciiString::TheEmptyString, resolveThingTemplate(actStr(a, 0).str()), resolveTeam(actStr(a, 1), rauParityOn()), *at->getPosition(), 0.0f);
}

/// 0x587540: the dead ones too
void opTeamSetDisabled(const RA3ScriptAction *a)
{
	for (Object *m : membersOf(resolveTeam(actStr(a, 0))))
		setDisabledByWord(m, actStr(a, 1), actBool(a, 2));
}

/// 0x58F360
void opPlayerSetDisabled(const RA3ScriptAction *a)
{
	for (const Player *p : playersOf(a, 0))
		for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(p->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES))
			if (Object *obj = TheGameLogic->findObjectByID(id))
				if (!obj->isEffectivelyDead())
					setDisabledByWord(obj, actStr(a, 1), actBool(a, 2));
}

/// 0x59CDB0
void opOreNodeMaximum(const RA3ScriptAction *a)
{
	if (RA3OreNodeBehavior *node = RA3OreNodeBehavior::of(unitOrRemains(actStr(a, 0))))
		node->setMaxGatheredValue(actInt(a, 1, 0));
}

/// 0x59C270: out of the world, to the place, and back. Its angle, or the one it has, to the nearest of 45 + 90 k degrees
void opTeleportStructure(const RA3ScriptAction *a)
{
	Object *u = unitOrRemains(actStr(a, 0));
	const Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
	if (!u || !wp)
		return;
	const Real angle = RA3PlacementAssist::snapAngle(actBool(a, 3) ? u->getOrientation() : actReal(a, 2, 0.0f));
	TheAI->pathfinder()->removeObjectFromPathfindMap(u);
	u->setOrientation(angle);
	u->setPosition(wp->getLocation());
	TheAI->pathfinder()->addObjectToPathfindMap(u);
	u->handlePartitionCellMaintenance();
}

// ---- the picture and the sound

/// 0x59CD20: a ShaderOverride asset. (The original looks its name up once for good, a static, so that every later use has the
/// first one's; ours looks each up. Uprising's maps use it once.)
void opShaderOverride(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	Drawable *draw = u ? u->getDrawable() : nullptr;
	const Sage::Asset *shader = TheSageAssetManager ? TheSageAssetManager->find("ShaderOverride", actStr(a, 1).str()) : nullptr;
	if (draw && shader)
		RA3DrawableExtension::setRiftShader(draw, actBool(a, 2) ? shader : nullptr);
}

/// 0x5981D0: RESET_CAMERA (0x57BBD0) where the object is
void opResetCameraAtNamed(const RA3ScriptAction *a)
{
	const Object *u = unitOrRemains(actStr(a, 0));
	if (u && TheTacticalView)
		resetCameraTo(u->getPosition(), nullptr, a);
}

/// 0x587640
void opBloomIntensity(const RA3ScriptAction *a)
{
	if (TheTacticalView)
		TheTacticalView->setBloomIntensity(actReal(a, 0, 0.0f));
}

/// 0x58F8F0
void opLookupTexture(const RA3ScriptAction *a)
{
	if (TheTacticalView)
		TheTacticalView->setLookupTexture(actStr(a, 0));
}

/// 0x55DF00: 0 .. 1 of TheDisplay's vt+0xD4 (0x5CA4B0: the level of the shroud past the map's border)
void opBorderShroud(const RA3ScriptAction *a)
{
	if (TheDisplay)
		TheDisplay->setBorderShroudLevel(static_cast<UnsignedByte>(std::max(0.0f, std::min(1.0f, actReal(a, 0, 0.0f))) * 255.0f));
}

/// 0x55E010 with 4: hundredths
void opSound3DVolume(const RA3ScriptAction *a)
{
	if (TheAudio)
		TheAudio->setVolume(std::max(0.0f, std::min(1.0f, actReal(a, 0, 0.0f) * 0.01f)), AudioAffect_Sound3D);
}

// ---- powers and commands

/// 0x599DF0: the command of that name at the place where the object is
void opNamedCommandAtNamedPosition(const RA3ScriptAction *a)
{
	if (const Object *target = unitOrRemains(actStr(a, 2)))
	{
		const Coord3D place = *target->getPosition();
		runUnitCommand(unitOrRemains(actStr(a, 0)), actStr(a, 1), nullptr, &place);
	}
}

/// 0x599B90, 0x58DB80: the first of the players that has the power
void opFirePowerOnNamed(const RA3ScriptAction *a)
{
	Object *target = unitOrRemains(actStr(a, 2));
	const RA3SpecialPowerTemplate *sp = target ? resolveSpecialPowerTemplate(actStr(a, 1).str()) : nullptr;
	if (!sp)
		return;
	for (const Player *p : playersOf(a, 0))
		if (RA3SpecialPowerModule *power = scriptPowerOf(p, sp))
		{
			if (rauParityOn())
				power->doSpecialPowerAtLocation(target->getPosition(), INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);		// (ra3ep1 0x599B90 -> 0x58DB80 vt+0x34)
			else
				power->doSpecialPowerAtObject(target, COMMAND_FIRED_BY_SCRIPT);
			return;
		}
}

/// 0x58E030, 0x58DD10
void opFirePowerAtTwoWaypoints(const RA3ScriptAction *a)
{
	const Waypoint *first = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
	const Waypoint *second = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 3)) : nullptr;
	const RA3SpecialPowerTemplate *sp = first && second ? resolveSpecialPowerTemplate(actStr(a, 1).str()) : nullptr;
	if (!sp)
		return;
	const Coord3D places[2] = { *first->getLocation(), *second->getLocation() };
	for (const Player *p : playersOf(a, 0))
		if (RA3SpecialPowerModule *power = scriptPowerOf(p, sp))
		{
			power->doSpecialPowerAtPoints(places, 2, COMMAND_FIRED_BY_SCRIPT);
			return;
		}
}

// ---- the interface

/// 0x587600: the in-game interface (its listener 0xAE93D0: 0xACB160, 0xACB170) fades its upper sidebar in or out (0xAF5290)
void opToggleRadarUI(const RA3ScriptAction *a)
{
	state().upperSidebarHidden = !actBool(a, 0);
}

/// 0x587620: TheDrawableSelection (its listener: 0x5227A0, 0x5227B0) is locked or free again
void opToggleSelectionLock(const RA3ScriptAction *a)
{
	state().selectionLocked = actBool(a, 0);
}

// ---- scripts

/// 0x5ABEF0 with its last argument 1: the script's copy is run (the one of 0x59A8E0 marks the script itself as sequential)
void opRunSequentialCopy(const RA3ScriptAction *a)
{
	const Object *obj = unitOrRemains(actStr(a, 0));
	const FoundScript found = findScoped(actStr(a, 1));
	if (!obj || !found.script)
		return;
	SequentialScript run;
	run.script = found.script;
	if (rauParityOn())
	{
		// (ra3ep1 0x5ABEF0 -> 0x5AA2A0(script, 1) -> 0x59FB80(1) / 0x595790(1)):
		// Deep-copy script and immediately freeze every non-"<This Object>" UNIT(14) parameter's current target ObjectID.
		run.ownedScript = std::shared_ptr<RA3Script>(found.script->clone());
		run.script = run.ownedScript.get();
		const auto freezeParm = [](RA3ScriptParameter &p)
		{
			if (p.m_type != RA3ScriptParameter::UNIT || p.m_string == "<This Object>" || p.m_string.isEmpty() || p.m_string.str()[0] == '\x1F')
				return;
			if (const Object *bound = unitOrRemains(p.m_string))
			{
				p.m_boundObjectID = bound->getID();
				const std::string frozen = "\x1F" + std::to_string(bound->getID()) + "\x1F" + p.m_string.str();
				p.m_string = frozen.c_str();
			}
		};
		for (RA3ScriptOrCondition *clause = run.ownedScript->m_or.get(); clause; clause = clause->m_next.get())
			for (RA3ScriptCondition *c = clause->m_first.get(); c; c = c->m_next.get())
				for (RA3ScriptParameter &p : c->m_parms)
					freezeParm(p);
		for (RA3ScriptAction *head : { run.ownedScript->m_action.get(), run.ownedScript->m_falseAction.get() })
			for (RA3ScriptAction *act = head; act; act = act->m_next.get())
				for (RA3ScriptParameter &p : act->m_parms)
					freezeParm(p);
	}
	run.owner = found.owner;
	run.objectID = obj->getID();
	appendSequence(run, TRUE);
}

void runScriptForObject(const AsciiString &scriptName, Object *obj, Team *team);	// RAUScriptEvents.inl

/// 0x5AF1F0: <This Object> the member, <This Team> the team
void opForEachMember(const RA3ScriptAction *a)
{
	if (Team *team = resolveTeam(actStr(a, 0)))
		for (Object *m : membersOf(team))
			runScriptForObject(actStr(a, 1), m, team);
}

/// 0x5AF300: <This Team> the object's
void opForEachPlayerObject(const RA3ScriptAction *a)
{
	for (const Player *p : playersOf(a, 0))
	{
		const std::set<ObjectID> ids = RA3GlobalSettings1C::playerObjectSet(p->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES);
		for (const ObjectID id : ids)
			if (Object *obj = TheGameLogic->findObjectByID(id))
				runScriptForObject(actStr(a, 1), obj, obj->getTeam());
	}
}

/// Whether the action is one of these; it is done then.
Bool runRauAction(const RA3ScriptAction *a)
{
	static const std::unordered_map<std::string, CheckedAction> s_actions = {
		{ "SET_LAST_CREATED_UNIT_TO_REFERENCE", opReferenceToLastCreated },
		{ "SET_REFERENCE_TO_RANDOM_TEAM_MEMBER", opReferenceToRandomMember },
		{ "SET_REFERENCE_TO_FIRST_TEAM_MEMBER_IN_AREA", opReferenceToFirstMemberInArea },
		{ "SET_AREA_REFERENCE", opAreaReference },
		{ "MOVE_NAMED_UNIT_TO_UNIT", opMoveNamedToNamed },
		{ "MOVE_TEAM_TO_UNIT", opMoveTeamToNamed },
		{ "CREATE_UNNAMED_ON_TEAM_AT_NAMED_OBJECT_LOCATION", opCreateAtNamed },
		{ "TEAM_SET_DISABLED", opTeamSetDisabled },
		{ "PLAYER_SET_DISABLED", opPlayerSetDisabled },
		{ "ORE_NODE_SET_MAX_GATHER_VALUE", opOreNodeMaximum },
		{ "NAMED_USE_LOGIC_COMMAND_ABILITY_ON_NAMED_POSITION", opNamedCommandAtNamedPosition },
		{ "FIRE_SPECIAL_POWER_ON_UNIT", opFirePowerOnNamed },
		{ "PLAYER_FIRE_MULTI_TARGET_SPECIAL_POWER_AT_WAYPOINTS", opFirePowerAtTwoWaypoints },
		{ "UNIT_EXECUTE_SEQUENTIAL_SCRIPT_COPY", opRunSequentialCopy },
		{ "FOR_EACH_TEAM_MEMBER_EXECUTE_SCRIPT", opForEachMember },
		{ "FOR_EACH_PLAYER_OBJECT_EXECUTE_SCRIPT", opForEachPlayerObject },
		{ "EVALUATE_SCRIPT", opNothing },
		{ "TELEPORT_STRUCTURE", opTeleportStructure },
		{ "TOGGLE_SHADER_OVERRIDE", opShaderOverride },
		{ "RESET_CAMERA_AT_OBJECT", opResetCameraAtNamed },
		{ "SET_BLOOM_INTENSITY", opBloomIntensity },
		{ "SET_TEXTURE_LOOKUP_TABLE", opLookupTexture },
		{ "SOUND_3D_ONLY_SET_VOLUME", opSound3DVolume },
		{ "BORDER_SHROUD_SET_OPACITY", opBorderShroud },
		{ "TOGGLE_RADAR_UI", opToggleRadarUI },
		{ "TOGGLE_LOCK_CURRENT_SELECTION", opToggleSelectionLock },
	};
	if (!rauScriptsOn() || !TheGameLogic)
		return FALSE;
	const auto it = s_actions.find(a->getRA3Name().str());
	if (it == s_actions.end())
		return FALSE;
	it->second(a);
	return TRUE;
}
