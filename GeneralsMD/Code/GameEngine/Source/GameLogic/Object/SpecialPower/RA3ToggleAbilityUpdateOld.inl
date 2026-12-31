// RA3ToggleAbilityUpdateOld.inl: the toggle as it went before it was on the ability machine (CSE_RA3_ABILITY_KINDS_OLD=1; Command & Conquer 3's
// games). Part of RA3ToggleAbilityUpdate.cpp

void RA3ToggleAbilityUpdate::applyStateOld( Int state, Bool on, AIUpdateInterface *swapTo, Int swapSet )
{
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if (state < 0 || state >= (Int)states.size())
		return;
	const RA3ToggleAbilityUpdateModuleData::State &st = states[state];
	Object *obj = getObject();
	for (const AsciiString &s : st.statuses)
		RA3WeaponStatuses::setByData(obj, s.str(), on);
	// CustomSageEngine (rules 4, E145 12-04, the weapon package one: T26B-4 / B-2) out of the spider hole (a state with IN_SPIDER_HOLE left)
	// its NO_COLLISIONS off in the switch's frame, as the original (test26 J, 7 / 7, E3); RA3SpiderHoleUpdate clears it the frame
	// after. Dug in, ours has it the frame after the switch, as the original (its Module list wakes SpiderHoleUpdate the next frame,
	// R45C-6: the quirk B-2, kept). CSE_RA3_SPIDER_NOCOLL_OLD=1: as before
	if (!on && ra3SpiderNoCollOn())
		for (const AsciiString &s : st.statuses)
			if (s.compareNoCase("IN_SPIDER_HOLE") == 0)
				obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
	if (st.conditions.any())
	{
		if (on)
			obj->setModelConditionFlags(st.conditions);
		else
			obj->clearModelConditionFlags(st.conditions);
	}
	if (st.armorSet > 0)
	{
		RA3ArmorTemplateSet::setObjectFlag(obj, (RA3ArmorSetType)st.armorSet, on);
	}
	if (on && rauToggleOn() && !st.activeGeometries.empty() && TheNameKeyGenerator)
	{
		std::vector<Int> gks;
		for (const AsciiString &gn : st.activeGeometries)
			if (gn.isNotEmpty())
				gks.push_back((Int)TheNameKeyGenerator->nameToKey(gn));
		if (!gks.empty())
			obj->setGeometryInfo(RA3GeometryInfo::filteredByNames(obj->getTemplate()->getTemplateGeometryInfo(), gks));
	}
	// CustomSageEngine (rules 4, E168 12-06, FIRSTMODULE; 7CB660, E1 + E2) a switch to another AI module (switchToOld): leaving, the old module takes
	// the new state's set (7CB769), not woken (it goes to sleep); entering, after the statuses, conditions and armor, the object is
	// handed over (RA3AIUpdateInterface::ra3SwapTo: 7AF220 and the tail's set; the new module awake from the next frame, not woken now)
	if (swapTo != nullptr)
	{
		if (AIUpdateInterface *ai = obj->getAI())
		{
			if (!on)
			{
				if (swapSet >= 0)
					ai->chooseLocomotorSet((LocomotorSetType)swapSet);
			}
			else
			{
				RA3AIUpdateInterface::fromAI(ai)->ra3SwapTo(swapTo, st.locomotorSet);
				if (rauForceIdleOn(getRA3ToggleAbilityUpdateModuleData()))
					RA3Orders::aiIdle(swapTo, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
			}
		}
	}
	else if (st.locomotorSet >= 0)
		if (AIUpdateInterface *ai = obj->getAI())
		{
			ai->chooseLocomotorSet(on ? (LocomotorSetType)st.locomotorSet : LOCOMOTORSET_NORMAL);
			// (R5.9) an idle unit's AI sleeps: wake it, so that a flying locomotor takes it up to its height (a ground
			// one down) without an order
			ai->wakeAIUpNow();
		}
	if (st.modifier.isNotEmpty())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
		{
			if (on)
				pool->add(st.modifier);
			else
				pool->remove(st.modifier);
		}
	for (Int type : st.disabled)
	{
		if (on)
			obj->setDisabled((DisabledType)type);
		else
			obj->clearDisabled((DisabledType)type);
	}
}

//-------------------------------------------------------------------------------------------------
/** Leaves its state for the next one: its statuses... and the sound of entering it. */
//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::switchToOld( Int next )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	// CustomSageEngine (rules 4, E168 12-06, the Sea-wing package FIRSTMODULE; r47_result_C 3-3, 7CB660 / 7AF220, E1 + E2; t33c E, E3) the next
	// state names another AI module than the object's (made under rules 4 only): the object handed over to it (applyStateOld, swapTo)
	AIUpdateInterface *ra3NewAI = ra3StateAI(next);
	if (ra3NewAI == getObject()->getAI() || getObject()->getAI() == nullptr || getObject()->isEffectivelyDead())
		ra3NewAI = nullptr;
	m_ra3Swapped = ra3NewAI != nullptr;
	const Int ra3NewSet = next >= 0 && next < (Int)d->m_states.size() ? d->m_states[next].locomotorSet : -1;
	applyStateOld(m_state, FALSE, ra3NewAI, ra3NewSet);
	ra3ListWake(m_state, FALSE);	// (rules 4, E153 12-05, BHR-4 / BHR-5: 70B170, the old state's list asleep)
	m_state = next;
	applyStateOld(m_state, TRUE, ra3NewAI);
	ra3ListWake(m_state, TRUE);	// (rules 4, E153 12-05, BHR-4 / BHR-5: 70B170, the new state's list)
	ra3ReloadAll();	// (rules 4, E145 12-04, BHR-1: 7CB660's tail, 7A8420)
	// (R10.10) the game's object scripts (what they do is drawn only)
	RA3ObjectScripts::genericEvent(getObject(), d->m_states[m_state].luaEvent);
	const AsciiString &sound = d->m_states[m_state].sound;
	if (sound.isNotEmpty() && TheAudio)
	{
		AudioEventRTS ev(sound);
		ev.setObjectID(getObject()->getID());
		TheAudio->addAudioEvent(&ev);
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (test11b T3 / T4, E3; IDA round 13, 13.5): with RECONSTITUTE_STORED_COMMAND (the data's Options: the Tank
	Bounty Hunter's, the Peacekeeper's, the Hammer tank's... 22 of the 25 toggles) a switch keeps the unit's command
	(its current one: the last it was given, RA3AIUpdateInterface::ra3StoreCommand) and gives it again once switched
	(ra3RestoreStoredCommand: its next AI update). The original's Tank Bounty Hunter digging in as it walks stops there
	(its move given again fails in the hole: IMMOBILE_ALLOW_ROTATE, AIInternalMoveToState) and, out again, walks on to
	where it was going (f1685 -> f1705, every one of 13 switches); one in its hole sent to move, attack or force-move (half
	of a selection dug in) stays there and does the last of them when it comes out (f1685, f1797, f1903). Called off while
	unpacking, it is not given back. CSE_RA3_DIG_KEEP_ORDER_OLD=1: not kept, as before */
//-------------------------------------------------------------------------------------------------
static Bool ra3KeepsOrder( const RA3ToggleAbilityUpdateModuleData *d )
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_DIG_KEEP_ORDER_OLD") && CSE_LOGIC_ENV("CSE_RA3_DIG_KEEP_ORDER_OLD")[0] == '1';
	// (the BUSY package, B4) RECONSTITUTE_STORED_COMMAND from AbilityOptions (bit 26) unless CSE_RA3_ABILITY_OPTPARSE_OLD=1
	const Bool reconstitute = RA3SpecialAbilityUpdate::optParseOn() ? ((d->m_abilityOptions[0] >> 26) & 1) != 0 : d->m_reconstitute;
	return reconstitute && !old;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, S-A4 = SM-08 (2); t33cE_decode_p2 2-1 / 3-1, E3: the Sea-wing's 13 switches) a toggle whose states have
	their own AI modules (the data's AIUpdateModuleId: HandOverCommand) hands the unit's command to the new module at the
	switch, in the message's segment (7AF220 -> 7CB909 -> 7AF308), its source kept; the RECONSTITUTE toggles' give-back
	(7DA0D9, segments 3 / 4: ra3StoreCommand / giveToggleBackOld) is not done for it. Ours has one AI module: the current
	command given again at once (RA3AIUpdateInterface::ra3HandOverCommand). Only at a switch with no unpacking or packing
	time (the Sea-wing's 0; STAND-IN for one with a time). CSE_RA3_TOGGLE_GIVEBACK_OLD=1: as before */
static Bool ra3HandsOver( const RA3ToggleAbilityUpdateModuleData *d, Int next )
{
	if (!d->m_handOver || !RA3AIUpdateInterface::ra3GiveBackNowOn())
		return FALSE;
	return (next == 0 ? d->m_packFrames : d->m_unpackFrames) == 0;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::giveToggleBackOld()
{
	if (ra3KeepsOrder(getRA3ToggleAbilityUpdateModuleData()))
		if (AIUpdateInterface *ai = getObject()->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3RestoreStoredCommand();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, R40D-5 / R40D-17 / KP-5; IDA round 41 B 1.5, E1: the ability machine under the root's 96, 8107C0: 99
	SA_AIUnpackState (7EE300: 6F60F0, PACKED and UnpackTime != 0 -> 758730: UNPACKING, status 73), 100 Prepare, 101 Trigger
	(7EE2A0 = the toggle's switch 7CB9A0: 7BBFD0's trigger, then the next state), 102 SA_AIPackState (7EE150: 6F60A0, UNPACKED
	and PackTime != 0 -> 774230: PACKING, status 73; its update counts down, the unit stands), 103 Finish, then 96's end 773E10
	(RECONSTITUTE: the kept command given back); its start 73F6E0 (command 85); both ways the module's UnpackTime / PackTime.
	t23b, E3: with no PackTime (the Hammer's leech beam, the miner's armour) the unit does not stop; with 1 s (the Flak
	trooper's magnetic mine, the Conscript's Molotovs) it stops from the 2nd-3rd frame and moves on to the same goal from the
	16th-18th; a new move meanwhile goes at once) a press: the unit's command kept (RECONSTITUTE_STORED_COMMAND), the unit into
	96 (RA3Orders::aiDoSpecialPower, our command 85: a move it was making ends there, its path dropped as that state's cleanup
	drops it, the command given back paths again: KP-5); with an UnpackTime UNPACKING and status 73 that long, then the switch;
	without, the switch at once. With a PackTime PACKING and status 73 that long, the unit standing in 96, then its command
	given back (by its AI update next: 7D9F10); without, given back at once (as before). A command meanwhile takes the unit out
	of 96 (7EEA40 -> 773E10's abort: ra3FlowCallOffFor): no switch not made yet, nothing given back; a press meanwhile calls it
	off and starts again (test5 f5866). STAND-IN: statuses 25 / 153 (73F6E0) and 26 (740440) not set; a unit inside a
	container, or whose commands are kept now (77 / 93 / frozen: the original keeps its command 85 then), not put in 96 (the
	sequence runs, the unit not held, nothing calls it off). CSE_RA3_TOGGLE_FLOW_OLD=1: as before (the next state's time first,
	then the switch; the unit not held) */
//-------------------------------------------------------------------------------------------------
static Bool toggleFlowOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_FLOW_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// CustomSageEngine (rules 4, Route 1 R1-1 TOGGLE_STATUS_EXACT: 0x73F6E0 sets 25 NO_AUTO_ACQUIRE & 153 SPECIALABILITY_ACTIVE on non-INSTANT AI units,
/// 0x740440 sets 26 USING_ABILITY & 73 at Trigger, 0x773E10 clears 25/26/73/153 at Finish/abort while preserving state-owned statuses, E1 + E2)
static Bool toggleStatusExactOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_STATUS_EXACT_OLD");
	return TheGlobalData->m_ra3Only && toggleFlowOn() && !(v != nullptr && v[0] == '1');
}

static Bool toggleStateHasStatus( const RA3ToggleAbilityUpdateModuleData *d, Int state, const char *name )
{
	if (d == nullptr || state < 0 || state >= (Int)d->m_states.size())
		return FALSE;
	for (const AsciiString &s : d->m_states[state].statuses)
		if (s.compareNoCase(name) == 0)
			return TRUE;
	return FALSE;
}

static void toggleClearFlowStatuses( Object *obj, const RA3ToggleAbilityUpdateModuleData *d, Int state )
{
	if (!toggleStatusExactOn())
		return;
	if (!toggleStateHasStatus(d, state, "NO_AUTO_ACQUIRE"))
		RA3WeaponStatuses::set(obj, "NO_AUTO_ACQUIRE", FALSE);
	if (!toggleStateHasStatus(d, state, "USING_ABILITY"))
		RA3WeaponStatuses::set(obj, "USING_ABILITY", FALSE);
	if (!toggleStateHasStatus(d, state, "SPECIALABILITY_ACTIVE"))
		RA3WeaponStatuses::set(obj, "SPECIALABILITY_ACTIVE", FALSE);
}

/// (rules 4, R40D-5) its commands are kept now, not run (AIUpdateInterface::aiDoCommand's gate: 77 / 93 / frozen)
static Bool ra3CommandsKeptNow( const Object *obj, const AIUpdateInterface *ai )
{
	static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	return (ignoreAI >= 0 && RA3WeaponStatuses::isOn(obj, ignoreAI)) || (leaving >= 0 && RA3WeaponStatuses::isOn(obj, leaving)) ||
	  RA3AIUpdateInterface::fromAI(ai)->ra3FrozenNow();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E188 / E194 12-07, the playtest package: R48B-8, tog48; 7BBFD0 7BC19C-7BC213, E2 + E1; claude_docs/pkg_playtest_1207.md 2)
	the trigger modifier's frames at the trigger (7BBFD0 = the switch's moment, as ra3TriggeredOld): the import's RA3TriggerModifierFrames
	(trunc(trunc(s) x 15): the Japanese transformers' 15) over the modifier's own Duration (ours 24 / 22 / 24; the pool's ATTRMOD_FRAMES
	not applied to it). -1 = its own: CSE_RA3_TRIGGER_MODDUR_OLD=1, not rules 4, or no key */
static Int ra3TriggerFrames( const RA3ToggleAbilityUpdateModuleData *d )
{
	if (d->m_ra3TriggerModFrames < 0 || !RA3Pathfinder::ra3Rules4Game())
		return -1;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TRIGGER_MODDUR_OLD");
	return (old != nullptr && old[0] == '1') ? -1 : d->m_ra3TriggerModFrames;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::ra3TriggeredOld()
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	if (d->m_triggerModifier.isNotEmpty())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(getObject()))
			pool->add(d->m_triggerModifier, ra3TriggerFrames(d));	// (rules 4, E188 / E194 12-07, R48B-8)
	if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(getObject(), d->m_specialPowerTemplate))
		spm->markSpecialPowerTriggered(nullptr);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ToggleAbilityUpdate::ra3FlowPressOld( const RA3SpecialPowerTemplate *sp )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	Object *obj = getObject();
	// (test5 f5866) pressed while unpacking or packing up: called off, then from the start. CSE_RA3_TOGGLE_PENDING_OLD=1: refused
	if (m_flowStage != RA3_FLOW_NONE)
	{
		if (CSE_LOGIC_ENV("CSE_RA3_TOGGLE_PENDING_OLD") && CSE_LOGIC_ENV("CSE_RA3_TOGGLE_PENDING_OLD")[0] == '1')
			return FALSE;
		ra3FlowEndOld();
	}
	// (a state whose locomotors cannot be where it is: a Sea-wing over land stays in the air, as before)
	const Int next = (m_state + 1) % (Int)d->m_states.size();
	const Int nextSet = d->m_states[next].locomotorSet >= 0 ? d->m_states[next].locomotorSet
	  : d->m_states[m_state].locomotorSet >= 0 ? (Int)LOCOMOTORSET_NORMAL : -1;
	if (nextSet >= 0)
		if (const AIUpdateInterface *ai = obj->getAI())
			if (!RA3AIUpdateInterface::fromAI(ai)->ra3LocomotorSetWorksHere((LocomotorSetType)nextSet))
				return FALSE;
	// (S-A4) handed over at the switch: one with no unpacking or packing time (the Sea-wing's)
	const Bool forceIdle = rauForceIdleOn(d);
	const Bool handOver = !forceIdle && d->m_handOver && RA3AIUpdateInterface::ra3GiveBackNowOn() &&
	                      d->m_unpackFrames == 0 && d->m_packFrames == 0;
	AIUpdateInterface *ai = obj->getAI();
	if (ai != nullptr && !forceIdle && ra3KeepsOrder(d) && !handOver)
		RA3AIUpdateInterface::fromAI(ai)->ra3StoreCommand();
	const Bool in96 = ai != nullptr && !obj->isEffectivelyDead() && obj->getContainedBy() == nullptr && !ra3CommandsKeptNow(obj, ai) &&
	  RA3Orders::aiDoSpecialPower(ai, RA3Orders::ORIGIN_ABILITY, sp->getID(), nullptr, CMD_FROM_AI);
	if (toggleLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: toggle pressed, %d to %d (unpack %u, pack %u, in 96 %d)\n", TheGameLogic->getFrame(),
		  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)m_state, (int)next, d->m_unpackFrames, d->m_packFrames, (int)in96);
	if (toggleStatusExactOn() && ai != nullptr && (d->m_abilityOptions[0] & (1u << 15)) == 0)
	{
		RA3WeaponStatuses::set(obj, "NO_AUTO_ACQUIRE", TRUE);
		RA3WeaponStatuses::set(obj, "SPECIALABILITY_ACTIVE", TRUE);
		RA3AIUpdateInterface::fromAI(ai)->ra3ScanFreezeEdge();
	}
	if (d->m_unpackFrames > 0)
	{
		m_flowStage = RA3_FLOW_UNPACK;
		m_flowNext = next;
		m_flowEnd = TheGameLogic->getFrame() + d->m_unpackFrames;
		obj->setModelConditionState(MODELCONDITION_UNPACKING);
		RA3WeaponStatuses::set(obj, RA3_FLOW_STATUS, TRUE);
		setWakeFrame(obj, UPDATE_SLEEP(d->m_unpackFrames));
		return TRUE;
	}
	ra3FlowSwitchOld(next, handOver, TRUE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, R40D-5) 101 Trigger (7CB9A0: 7BBFD0's trigger, then the next state), then 102 Pack or the end */
void RA3ToggleAbilityUpdate::ra3FlowSwitchOld( Int next, Bool handOver, Bool atPress )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	Object *obj = getObject();
	if (m_flowStage == RA3_FLOW_UNPACK)
		obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_PACKING, MODELCONDITION_UNPACKING));
	ra3TriggeredOld();
	switchToOld(next);
	if (toggleLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: toggle switched to %d\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
		  (unsigned)obj->getID(), (int)m_state);
	if (d->m_packFrames > 0)
	{
		m_flowStage = RA3_FLOW_PACK;
		m_flowEnd = TheGameLogic->getFrame() + d->m_packFrames;
		obj->setModelConditionState(MODELCONDITION_PACKING);
		RA3WeaponStatuses::set(obj, RA3_FLOW_STATUS, TRUE);
		if (toggleStatusExactOn() && (d->m_abilityOptions[0] & (1u << 15)) == 0)
			RA3WeaponStatuses::set(obj, "USING_ABILITY", TRUE);
		if (atPress)
			setWakeFrame(obj, UPDATE_SLEEP(d->m_packFrames));
		return;
	}
	ra3FlowDoneOld(handOver, atPress);
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, R40D-5) 103 Finish and 96's end (773E10): the model's PACKING / UNPACKING and 73 off; RECONSTITUTE: the kept command
	given back (at a press in this frame's AI update, before its machine, as before; after the packing up by the next one) */
void RA3ToggleAbilityUpdate::ra3FlowDoneOld( Bool handOver, Bool atPress )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	Object *obj = getObject();
	if (m_flowStage != RA3_FLOW_NONE)
	{
		obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_PACKING, MODELCONDITION_UNPACKING));
		RA3WeaponStatuses::set(obj, RA3_FLOW_STATUS, FALSE);
		m_flowStage = RA3_FLOW_NONE;
		if (toggleLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u: toggle packed up\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			  (unsigned)obj->getID());
	}
	toggleClearFlowStatuses(obj, d, m_state);
	// CustomSageEngine (rules 4, E168 12-06, FIRSTMODULE) the switch handed the object to another AI module (switchToOld: 7AF220 gave it the command
	// there, the old one's kept command cleared): nothing handed over or given back here (96's end, 773E10: nothing kept)
	if (m_ra3Swapped)
		return;
	AIUpdateInterface *ai = obj->getAI();
	if (rauForceIdleOn(d))
	{
		if (ai != nullptr)
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
		return;
	}
	if (handOver && ai != nullptr)
	{
		RA3AIUpdateInterface::fromAI(ai)->ra3HandOverCommand();	// (S-A4: 7AF220)
		return;
	}
	giveToggleBackOld();
	if (atPress && ai != nullptr && ra3KeepsOrder(d) && RA3AIUpdateInterface::ra3GiveBackNowOn())
	{
		if (RA3AIUpdateInterface::ra3GiveBackSegmentOn())
			RA3AIUpdateInterface::fromAI(ai)->ra3WakeForGiveBack();
		else
			RA3AIUpdateInterface::fromAI(ai)->ra3GiveStoredNow();
	}
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, R40D-5) called off (773E10's abort): the model's PACKING / UNPACKING and 73 off, no switch, nothing given back */
void RA3ToggleAbilityUpdate::ra3FlowEndOld()
{
	if (m_flowStage == RA3_FLOW_NONE)
		return;
	Object *obj = getObject();
	if (toggleLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: toggle called off (step %d)\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
		  (unsigned)obj->getID(), (int)m_flowStage);
	obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_PACKING, MODELCONDITION_UNPACKING));
	RA3WeaponStatuses::set(obj, RA3_FLOW_STATUS, FALSE);
	toggleClearFlowStatuses(obj, getRA3ToggleAbilityUpdateModuleData(), m_state);
	m_flowStage = RA3_FLOW_NONE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ToggleAbilityUpdate::ra3FlowActiveFor( const Object *obj, UnsignedInt powerID )
{
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	if (!obj)
		return FALSE;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		const RA3ToggleAbilityUpdate *t = static_cast<const RA3ToggleAbilityUpdate *>(*m);
		const RA3SpecialPowerTemplate *sp = t->getRA3ToggleAbilityUpdateModuleData()->m_specialPowerTemplate;
		if (t->m_flowStage != RA3_FLOW_NONE && sp != nullptr && sp->getID() == powerID)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::ra3FlowCallOffFor( Object *obj, UnsignedInt powerID )
{
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	if (!obj)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3ToggleAbilityUpdate *t = static_cast<RA3ToggleAbilityUpdate *>(*m);
		const RA3SpecialPowerTemplate *sp = t->getRA3ToggleAbilityUpdateModuleData()->m_specialPowerTemplate;
		if (t->m_flowStage != RA3_FLOW_NONE && sp != nullptr && sp->getID() == powerID)
			t->ra3FlowEndOld();
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E187 12-07, the damage package: NBM-7): see the header */
Bool RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze( Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	Bool any = FALSE;
	if (!obj)
		return any;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3ToggleAbilityUpdate *t = static_cast<RA3ToggleAbilityUpdate *>(*m);
		if (t->m_flowStage == RA3_FLOW_NONE)
			continue;
		const RA3SpecialPowerTemplate *sp = t->getRA3ToggleAbilityUpdateModuleData()->m_specialPowerTemplate;
		if (t->m_flowStage == RA3_FLOW_PACK && sp != nullptr && sp->getReloadTime() == 0)
			continue;
		if (toggleLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u: toggle called off by the cold\n", TheGameLogic->getFrame(),
				obj->getTemplate()->getName().str(), (unsigned)obj->getID());
		t->ra3FlowEndOld();
		any = TRUE;
	}
	return any;
}
//-------------------------------------------------------------------------------------------------
/** (R5.13) unpacked or packed up: on to the state it was switching to */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ToggleAbilityUpdate::stepOld()
{
	// CustomSageEngine (rules 4, R40D-5) the sequence's unpacking (then the switch) or packing up (then its command back) over
	if (m_flowStage != RA3_FLOW_NONE)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (getObject()->isEffectivelyDead())
		{
			ra3FlowEndOld();
			return UPDATE_SLEEP_FOREVER;
		}
		if (now < m_flowEnd)
			return UPDATE_SLEEP(m_flowEnd - now);
		if (m_flowStage == RA3_FLOW_UNPACK)
			ra3FlowSwitchOld(m_flowNext, FALSE, FALSE);
		else
			ra3FlowDoneOld(FALSE, FALSE);
		return m_flowStage != RA3_FLOW_NONE && m_flowEnd > now ? UPDATE_SLEEP(m_flowEnd - now) : UPDATE_SLEEP_FOREVER;
	}
	if (m_pending < 0)
		return UPDATE_SLEEP_FOREVER;
	if (TheGameLogic->getFrame() < m_pendingFrame)
		return UPDATE_SLEEP(m_pendingFrame - TheGameLogic->getFrame());
	Object *obj = getObject();
	obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_PACKING, MODELCONDITION_UNPACKING));
	const Int next = m_pending;
	m_pending = -1;
	switchToOld(next);
	giveToggleBackOld();	// (test11b T3 / T4)
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ToggleAbilityUpdate::pressOld( const RA3SpecialPowerTemplate *specialPowerTemplate, UnsignedInt commandOptions )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || d->m_states.empty())
		return FALSE;
	// CustomSageEngine (rules 4, E226 12-11, the third cycle's L2: DISABLED_TOGGLE_KEEP; R49-24 (a), r49_result_C 1: 73F6E0 -> 71B6C0 makes the press
	// command 85 (source 2) with no disabled test, 787500 keeps it in the one slot like any command while the unit has a disabled type its
	// AI does not process, or 77 / 93 / the frozen time, E1 + E2) a press then: not switched, no ra3StoreCommand; kept as a power's order
	// (RA3AIUpdateInterface::ra3KeepToggleOrder: the last one wins), pressed again through its module once given (ra3GiveKeptCommand). This
	// replaces, with the switch unset, TOGGLE_FLOW's substitute below for a busy / frozen unit (switched at once, not put in 96).
	// CSE_RA3_DISABLED_TOGGLE_KEEP_OLD=1: as before
	if (AIUpdateInterface *ra3Ai = getObject()->getAI())
		if (RA3AIUpdateInterface::fromAI(ra3Ai)->ra3KeepToggleOrder(specialPowerTemplate, commandOptions))
			return TRUE;
	// CustomSageEngine (rules 4, R40D-5 / R40D-17 / KP-5) the ability machine's way (ra3FlowPressOld). CSE_RA3_TOGGLE_FLOW_OLD=1: below, as before
	if (toggleFlowOn())
		return ra3FlowPressOld(specialPowerTemplate);
	// (R5.13) still unpacking or packing up. (2026-10-31, test5) the original takes the order: it calls the switch off and
	// stays in its state (the Rocket Angel toggled at f5822, f5860 and f5866, 6 frames into its 1 s packing up, and shot
	// the lockdown beam at f5898; ours refused the third, stayed with the missiles and fired them). Which of "calls it off"
	// or "switches at once, packs up after" the original does: IDA 10.e9. CSE_RA3_TOGGLE_PENDING_OLD=1: refused, as before
	const Bool pendingOld = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_PENDING_OLD") && CSE_LOGIC_ENV("CSE_RA3_TOGGLE_PENDING_OLD")[0] == '1';
	if (m_pending >= 0)
	{
		if (pendingOld)
			return FALSE;
		m_pending = -1;
		getObject()->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_PACKING, MODELCONDITION_UNPACKING));
		if (d->m_triggerModifier.isNotEmpty())
			if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(getObject()))
				pool->add(d->m_triggerModifier, ra3TriggerFrames(d));	// (rules 4, E188 / E194 12-07, R48B-8)
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(getObject(), specialPowerTemplate))
			spm->markSpecialPowerTriggered(nullptr);
		return TRUE;
	}
	// (a state whose locomotors cannot be where it is: a Sea-wing over land stays in the air)
	const Int next = (m_state + 1) % (Int)d->m_states.size();
	const Int nextSet = d->m_states[next].locomotorSet >= 0 ? d->m_states[next].locomotorSet
		: d->m_states[m_state].locomotorSet >= 0 ? (Int)LOCOMOTORSET_NORMAL : -1;
	if (nextSet >= 0)
		if (const AIUpdateInterface *ai = getObject()->getAI())
			if (!RA3AIUpdateInterface::fromAI(ai)->ra3LocomotorSetWorksHere((LocomotorSetType)nextSet))
				return FALSE;
	// (test11b T3 / T4) its command kept, given back once switched (giveToggleBackOld); (S-A4) handed over at once instead
	const Bool handOver = ra3HandsOver( d, next );
	if (ra3KeepsOrder(d) && !handOver)
		if (AIUpdateInterface *ai = getObject()->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3StoreCommand();
	// (R5.13) unpacking to a state but the first, packing up back to it: the state when that is done (update)
	const UnsignedInt delay = next == 0 ? d->m_packFrames : d->m_unpackFrames;
	if (delay > 0)
	{
		m_pending = next;
		m_pendingFrame = TheGameLogic->getFrame() + delay;
		getObject()->setModelConditionState(next == 0 ? MODELCONDITION_PACKING : MODELCONDITION_UNPACKING);
		setWakeFrame(getObject(), UPDATE_SLEEP(delay));
	}
	else
	{
		switchToOld(next);
		AIUpdateInterface *ai = getObject()->getAI();
		if (m_ra3Swapped)
		{
			// CustomSageEngine (rules 4, E168 12-06, FIRSTMODULE) handed to another AI module in switchToOld (7AF220): nothing more here
		}
		else if (handOver && ai != nullptr)
			RA3AIUpdateInterface::fromAI(ai)->ra3HandOverCommand();	// (S-A4: 7AF220)
		else
		{
			giveToggleBackOld();
			// (S-A4; t33cE, E3: 7DA0D9 in the switch's frame) given back now when the gate lets it (STAND-IN: ours in the
			// message's segment, the original's in segments 3 / 4 of the same frame)
			if (ai != nullptr && ra3KeepsOrder(d) && RA3AIUpdateInterface::ra3GiveBackNowOn())
			{
				// CustomSageEngine (rules 4, F-21b; R37-21 (b), E1: 7DA0D9 in the unit's AI update 7D9F10, 489, before its machine, 511;
				// t33cE, E3) left to its AI update, woken for this frame: after the commands' segment it runs this frame and gives
				// the command back before its machine (in its own AI update: at once). CSE_RA3_GIVEBACK_SEGMENT_OLD=1: at once here
				if (RA3AIUpdateInterface::ra3GiveBackSegmentOn())
					RA3AIUpdateInterface::fromAI(ai)->ra3WakeForGiveBack();
				else
					RA3AIUpdateInterface::fromAI(ai)->ra3GiveStoredNow();
			}
		}
	}
	if (d->m_triggerModifier.isNotEmpty())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(getObject()))
			pool->add(d->m_triggerModifier, ra3TriggerFrames(d));	// (rules 4, E188 / E194 12-07, R48B-8)
	if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(getObject(), specialPowerTemplate))
		spm->markSpecialPowerTriggered(nullptr);
	return TRUE;
}
