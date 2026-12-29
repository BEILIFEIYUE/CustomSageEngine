// RAUScriptConds.inl -- the script conditions only Red Alert 3 Uprising has (ra3ep1_1.0.game; the addresses are its handlers).
//
// Included by RA3Scripts.cpp, once, behind RA3ScriptConds.inl, whose helpers it uses. evaluateRawRA3Condition asks
// rauCondition for a map of Uprising's. GGC_RAU_SCRIPTS_OLD=1: none of these.

/// 0x5A8829: a Commander's Challenge is on (the scenario manager 0x4F8BA0 has one, +24)
Bool condIsChallenge(const RA3ScriptCondition *)
{
	return RA3Game::activeChallenge()[0] != '\0';
}

/// 0x59D2B0: the exact type or one of the list's (0x70FCC0)
Bool condIsOfType(const RA3ScriptCondition *c)
{
	const Object *u = unitOrRemains(paramStr(c, 0));
	return u && isExactlyOfType(u, paramStr(c, 1));
}

/// 0x59D340: ... but for what it looks like; false for one that is not disguised
Bool condIsDisguisedAsType(const RA3ScriptCondition *c)
{
	const RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of(static_cast<const Object *>(unitOrRemains(paramStr(c, 0))));
	const ThingTemplate *looks = disguise ? disguise->getDisguisedTemplate() : nullptr;
	return looks && isTypeOrListed(looks, paramStr(c, 1));
}

/// 0x58FD50, 0x5716F0: PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA, for those with the model condition
Bool condTypeInAreaWithModelCondition(const RA3ScriptCondition *c)
{
	const PolygonTrigger *area = resolveTriggerArea(paramStr(c, 4));
	if (!area)
		return FALSE;
	Int n = 0;
	forEachInSet(playersOf(c, 0), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES, [&](const Object *obj)
	{
		const Bool hasCond = rauParityOn() ? hasOwnModelCondition(obj, paramStr(c, 5)) : unitHasRA3ModelCondition(obj, paramStr(c, 5));
		if (hasCond && isExactlyOfType(obj, paramStr(c, 3)) && !obj->isKindOf(KINDOF_INERT)
			&& obj->isInside(area) && !obj->isEffectivelyDead())
			++n;
	});
	const Int cmp = paramInt(c, 1, RA3ScriptParameter::EQUAL);
	if (rauParityOn() && (cmp < 0 || cmp > RA3ScriptParameter::NOT_EQUAL))
		return FALSE;
	return compareInts(n, cmp, paramInt(c, 2, 0));
}

/// Whether the condition is one of these; its answer then.
Bool rauCondition(const RA3ScriptCondition *c, Bool &answer)
{
	static const std::unordered_map<std::string, CheckedCondition> s_conditions = {
		{ "GAME_TYPE_IS_COMMANDERS_CHALLENGE", condIsChallenge },
		{ "IS_OBJECT_OF_TYPE", condIsOfType },
		{ "OBJECT_IS_DISGUISED_AS_TYPE", condIsDisguisedAsType },
		{ "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA_WITH_MODELCONDITION", condTypeInAreaWithModelCondition },
	};
	if (!rauScriptsOn() || !TheGameLogic)
		return FALSE;
	const auto it = s_conditions.find(c->getRA3Name().str());
	if (it == s_conditions.end())
		return FALSE;
	answer = it->second(c);
	return TRUE;
}
