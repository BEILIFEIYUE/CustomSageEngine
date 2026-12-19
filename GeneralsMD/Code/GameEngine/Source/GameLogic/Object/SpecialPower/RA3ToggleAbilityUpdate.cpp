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

// RA3ToggleAbilityUpdate.cpp -- Red Alert 3's ToggleStatusSpecialAbilityUpdate (RA3ToggleAbilityUpdate.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"	// (rules 4, E228 12-11, L3 TOGGLE_BIRTH_UNMADE) ruleSetOf

#define DEFINE_LOCOMOTORSET_NAMES

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"	// (rules 4, R40D-5) GGC_RA3_TOGGLE_LOG's names
#include "Common/Xfer.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, R40D-5) Pathfinder::ra3Rules4Game
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3LoseHealthUpdate.h"	// (rules 4, E153 12-05, package 9 Kirov: BHR-5) its Module list's wake
#include "GameLogic/Module/BodyModule.h"	// (rules 4, E153 12-05, BHR-4) the health look
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// (the BUSY package, B4) parseAbilityOptions, optParseOn
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"	// (rules 4, E145 12-04, BHR-1) Weapon::ra3ToggleReload
#include "GameLogic/RA3Orders.h"	// (rules 4, R40D-5) the unit into 96
#include "GameClient/RA3ObjectScripts.h"

#include <cstring>

namespace
{
// State = NONE | STATUS:<name> CONDITION:<name> ARMOR:<name> MODIFIER:<name> SOUND:<name> LUA:<data> ...
void parseState(INI *ini, void *, void *store, const void *)
{
	RA3ToggleAbilityUpdateModuleData::State st;
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
	{
		if (strnicmp(token, "STATUS:", 7) == 0)
			st.statuses.push_back(AsciiString(token + 7));
		else if (strnicmp(token, "CONDITION:", 10) == 0)
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(token + 10);
			if (bit >= 0)
				st.conditions.set(bit);
		}
		else if (strnicmp(token, "ARMOR:", 6) == 0)
			st.armorSet = ArmorSetFlags::getSingleBitFromName(token + 6);
		else if (strnicmp(token, "MODIFIER:", 9) == 0)
			st.modifier = token + 9;
		else if (strnicmp(token, "SOUND:", 6) == 0)
			st.sound = token + 6;
		else if (strnicmp(token, "LUA:", 4) == 0)
			st.luaEvent = token + 4;
		else if (strnicmp(token, "DISABLED:", 9) == 0)
		{
			// (Red Alert 3's names: HELD; the engine's: DISABLED_HELD. 11-02 audit: USER_PARALYZED is the engine's PARALYZED;
			// a name the engine has not is said, not left out silently)
			const char *dis = stricmp(token + 9, "USER_PARALYZED") == 0 ? "PARALYZED" : token + 9;
			AsciiString name("DISABLED_");
			name.concat(dis);
			Int bit = DisabledMaskType::getSingleBitFromName(name.str());
			if (bit < 0)
				bit = DisabledMaskType::getSingleBitFromName(dis);
			if (bit >= 0)
				st.disabled.push_back(bit);
			else
				fprintf(stderr, "[ra3ini] RA3ToggleAbilityUpdate: disabled type %s not known, left out\n", dis);
		}
		else if (strnicmp(token, "SWITCHLOCO:", 11) == 0)
		{
			// OpenCNC (rules 4, E153 12-05, package 9 Kirov: BHR-4) SWITCHLOCO:<set>:<MinimumHealth>:<frames>
			char buf[128];
			strncpy(buf, token + 11, sizeof(buf) - 1);
			buf[sizeof(buf) - 1] = 0;
			char *c1 = strchr(buf, ':');
			char *c2 = c1 ? strchr(c1 + 1, ':') : nullptr;
			if (c1 && c2)
			{
				*c1 = 0;
				*c2 = 0;
				AsciiString set("SET_");
				set.concat(buf);
				for (Int i = 0; TheLocomotorSetNames[i]; ++i)
					if (set.compareNoCase(TheLocomotorSetNames[i]) == 0)
						st.ra3SwitchSet = i;
				st.ra3SwitchMinHealth = (Real)atof(c1 + 1);
				const Int frames = atoi(c2 + 1);
				st.ra3SwitchFrames = frames > 0 ? (UnsignedInt)frames : 1;
			}
		}
		else if (strnicmp(token, "AIMODULE:", 9) == 0)
			st.ra3AIModule = token + 9;	// (rules 4, E168 12-06, FIRSTMODULE)
		else if (strnicmp(token, "GEOMETRY:", 9) == 0)
			st.activeGeometries.push_back(AsciiString(token + 9));
		else if (stricmp(token, "WAKE:LOSEHEALTH") == 0)
			st.ra3WakeLoseHealth = TRUE;	// (E153 12-05, package 9 Kirov: BHR-5)
		else if (strnicmp(token, "LOCOMOTOR:", 10) == 0)
		{
			AsciiString set("SET_");
			set.concat(token + 10);
			for (Int i = 0; TheLocomotorSetNames[i]; ++i)
				if (set.compareNoCase(TheLocomotorSetNames[i]) == 0)
					st.locomotorSet = i;
		}
	}
	static_cast<std::vector<RA3ToggleAbilityUpdateModuleData::State> *>(store)->push_back(st);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_specialPowerTemplate) },
		{ "State", parseState, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_states) },
		{ "TriggerModifier", INI::parseAsciiString, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_triggerModifier) },
		{ "UnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_unpackFrames) },
		{ "PackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_packFrames) },
		{ "ReconstituteStoredCommand", INI::parseBool, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_reconstitute) },
		{ "HandOverCommand", INI::parseBool, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_handOver) },	// (S-A4)
		{ "ForceIdleAfterToggle", INI::parseBool, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_forceIdleAfterToggle) },
		{ "RA3ReloadAllOnToggle", INI::parseBool, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_ra3ReloadAll) },	// (E145 12-04, BHR-1)
		{ "RA3TriggerModifierFrames", INI::parseInt, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_ra3TriggerModFrames) },	// (E188 / E194 12-07, R48B-8)
		{ "RA3ReloadEntry", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_ra3ReloadEntries) },	// (E228 12-11, L3)
		{ "AbilityOptions", RA3SpecialAbilityUpdateModuleData::parseAbilityOptions, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_abilityOptions) },	// (the BUSY package, B4)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ToggleAbilityUpdate::RA3ToggleAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData ), m_state(0), m_pending(-1), m_pendingFrame(0), m_flowStage(0), m_flowNext(0),
	  m_flowEnd(0), m_ra3LocoCheck(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3ToggleAbilityUpdate::~RA3ToggleAbilityUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Int RA3ToggleAbilityUpdate::stateOf( const Object *obj, const SpecialPowerTemplate *sp )
{
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	if (!obj || !sp)
		return -1;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		const RA3ToggleAbilityUpdate *t = static_cast<const RA3ToggleAbilityUpdate *>(*m);
		if (t->getRA3ToggleAbilityUpdateModuleData()->m_specialPowerTemplate == sp)
			return t->m_state;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::luaEventsOf( const Object *obj, std::vector<AsciiString> &out )
{
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	if (!obj)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		const RA3ToggleAbilityUpdate *t = static_cast<const RA3ToggleAbilityUpdate *>(*m);
		const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = t->getRA3ToggleAbilityUpdateModuleData()->m_states;
		if (t->m_state >= 0 && t->m_state < (Int)states.size() && states[t->m_state].luaEvent.isNotEmpty())
			out.push_back(states[t->m_state].luaEvent);
	}
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E145 12-04, the weapon package one: T26B-4 / B-2; claude_docs/wpnpkg_1204.md) GGC_RA3_SPIDER_NOCOLL_OLD (=1: as before)
static Bool ra3SpiderNoCollOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SPIDER_NOCOLL_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** A state's statuses, model conditions, armor set and attribute modifier on (entering it) or off (leaving it). */
//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E153 12-05, package 9 Kirov: BHR-4; claude_docs/pkg9_1205.md) GGC_RA3_SWITCHLOCO_OLD (=1: as before)
static Bool ra3SwitchLocoOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SWITCHLOCO_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Bool rauToggleOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *toggleOld = GGC_LOGIC_ENV("GGC_RAU_TOGGLE_OLD");
	return Pathfinder::ra3Rules4Game() && !(compatOld && compatOld[0] == '1') && !(toggleOld && toggleOld[0] == '1');
}

static Bool rauForceIdleOn(const RA3ToggleAbilityUpdateModuleData *d)
{
	return d && d->m_forceIdleAfterToggle && rauToggleOn();
}

/** OpenCNC (rules 4, E168 12-06, the Sea-wing package FIRSTMODULE; r47_result_C 3-3, E1 + E2: 7CB660 old[26] / new[26]) the AI module a
	state names (the data's AIUpdateModuleId: AIMODULE:<our tag>), when made (AIUpdateInterface::ra3FirstModuleOn); nullptr none */
AIUpdateInterface *RA3ToggleAbilityUpdate::ra3StateAI( Int state )
{
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if (state < 0 || state >= (Int)states.size() || states[state].ra3AIModule.isEmpty() || !AIUpdateInterface::ra3FirstModuleOn())
		return nullptr;
	const NameKeyType tag = TheNameKeyGenerator->nameToKey(states[state].ra3AIModule);
	for (BehaviorModule **m = getObject()->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleTagNameKey() == tag)
			return (*m)->getAIUpdateInterface();
	return nullptr;
}

void RA3ToggleAbilityUpdate::applyState( Int state, Bool on, AIUpdateInterface *swapTo, Int swapSet )
{
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if (state < 0 || state >= (Int)states.size())
		return;
	const RA3ToggleAbilityUpdateModuleData::State &st = states[state];
	Object *obj = getObject();
	for (const AsciiString &s : st.statuses)
	{
		RA3WeaponStatuses::set(obj, s.str(), on);
		const Int status = ObjectStatusMaskType::getSingleBitFromName(s.str());
		if (RA3WeaponStatuses::mirrorsToEngine(status))
			obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)status), on);
	}
	// OpenCNC (rules 4, E145 12-04, the weapon package one: T26B-4 / B-2) out of the spider hole (a state with IN_SPIDER_HOLE left)
	// its NO_COLLISIONS off in the switch's frame, as the original (test26 J, 7 / 7, E3); RA3SpiderHoleUpdate clears it the frame
	// after. Dug in, ours has it the frame after the switch, as the original (its Module list wakes SpiderHoleUpdate the next frame,
	// R45C-6: the quirk B-2, kept). GGC_RA3_SPIDER_NOCOLL_OLD=1: as before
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
	if (st.armorSet >= 0)
	{
		if (on)
			obj->setArmorSetFlag((ArmorSetType)st.armorSet);
		else
			obj->clearArmorSetFlag((ArmorSetType)st.armorSet);
	}
	if (on && rauToggleOn() && !st.activeGeometries.empty() && TheNameKeyGenerator)
	{
		std::vector<Int> gks;
		for (const AsciiString &gn : st.activeGeometries)
			if (gn.isNotEmpty())
				gks.push_back((Int)TheNameKeyGenerator->nameToKey(gn));
		if (!gks.empty())
			obj->setGeometryInfo(obj->getTemplate()->getTemplateGeometryInfo().filteredRA3ByNames(gks));
	}
	// OpenCNC (rules 4, E168 12-06, FIRSTMODULE; 7CB660, E1 + E2) a switch to another AI module (switchTo): leaving, the old module takes
	// the new state's set (7CB769), not woken (it goes to sleep); entering, after the statuses, conditions and armor, the object is
	// handed over (AIUpdateInterface::ra3SwapTo: 7AF220 and the tail's set; the new module awake from the next frame, not woken now)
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
				ai->ra3SwapTo(swapTo, st.locomotorSet);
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
			ai->ra3WakeUpNow();
		}
	if (st.modifier.isNotEmpty())
		if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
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
void RA3ToggleAbilityUpdate::switchTo( Int next )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	// OpenCNC (rules 4, E168 12-06, the Sea-wing package FIRSTMODULE; r47_result_C 3-3, 7CB660 / 7AF220, E1 + E2; t33c E, E3) the next
	// state names another AI module than the object's (made under rules 4 only): the object handed over to it (applyState, swapTo)
	AIUpdateInterface *ra3NewAI = ra3StateAI(next);
	if (ra3NewAI == getObject()->getAI() || getObject()->getAI() == nullptr || getObject()->isEffectivelyDead())
		ra3NewAI = nullptr;
	m_ra3Swapped = ra3NewAI != nullptr;
	const Int ra3NewSet = next >= 0 && next < (Int)d->m_states.size() ? d->m_states[next].locomotorSet : -1;
	applyState(m_state, FALSE, ra3NewAI, ra3NewSet);
	ra3ListWake(m_state, FALSE);	// (rules 4, E153 12-05, BHR-4 / BHR-5: 70B170, the old state's list asleep)
	m_state = next;
	applyState(m_state, TRUE, ra3NewAI);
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
/** OpenCNC (test11b T3 / T4, E3; IDA round 13, 13.5): with RECONSTITUTE_STORED_COMMAND (the data's Options: the Tank
	Bounty Hunter's, the Peacekeeper's, the Hammer tank's... 22 of the 25 toggles) a switch keeps the unit's command
	(its current one: the last it was given, AIUpdateInterface::ra3StoreCommand) and gives it again once switched
	(ra3RestoreStoredCommand: its next AI update). The original's Tank Bounty Hunter digging in as it walks stops there
	(its move given again fails in the hole: IMMOBILE_ALLOW_ROTATE, AIInternalMoveToState) and, out again, walks on to
	where it was going (f1685 -> f1705, every one of 13 switches); one in its hole sent to move, attack or force-move (half
	of a selection dug in) stays there and does the last of them when it comes out (f1685, f1797, f1903). Called off while
	unpacking, it is not given back. GGC_RA3_DIG_KEEP_ORDER_OLD=1: not kept, as before */
//-------------------------------------------------------------------------------------------------
static Bool ra3KeepsOrder( const RA3ToggleAbilityUpdateModuleData *d )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_DIG_KEEP_ORDER_OLD") && GGC_LOGIC_ENV("GGC_RA3_DIG_KEEP_ORDER_OLD")[0] == '1';
	// (the BUSY package, B4) RECONSTITUTE_STORED_COMMAND from AbilityOptions (bit 26) unless GGC_RA3_ABILITY_OPTPARSE_OLD=1
	const Bool reconstitute = RA3SpecialAbilityUpdate::optParseOn() ? ((d->m_abilityOptions[0] >> 26) & 1) != 0 : d->m_reconstitute;
	return reconstitute && !old;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, S-A4 = SM-08 (2); t33cE_decode_p2 2-1 / 3-1, E3: the Sea-wing's 13 switches) a toggle whose states have
	their own AI modules (the data's AIUpdateModuleId: HandOverCommand) hands the unit's command to the new module at the
	switch, in the message's segment (7AF220 -> 7CB909 -> 7AF308), its source kept; the RECONSTITUTE toggles' give-back
	(7DA0D9, segments 3 / 4: ra3StoreCommand / giveCommandBack) is not done for it. Ours has one AI module: the current
	command given again at once (AIUpdateInterface::ra3HandOverCommand). Only at a switch with no unpacking or packing
	time (the Sea-wing's 0; STAND-IN for one with a time). GGC_RA3_TOGGLE_GIVEBACK_OLD=1: as before */
static Bool ra3HandsOver( const RA3ToggleAbilityUpdateModuleData *d, Int next )
{
	if (!d->m_handOver || !AIUpdateInterface::ra3GiveBackNowOn())
		return FALSE;
	return (next == 0 ? d->m_packFrames : d->m_unpackFrames) == 0;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::giveCommandBack()
{
	if (ra3KeepsOrder(getRA3ToggleAbilityUpdateModuleData()))
		if (AIUpdateInterface *ai = getObject()->getAI())
			ai->ra3RestoreStoredCommand();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, R40D-5 / R40D-17 / KP-5; IDA round 41 B 1.5, E1: the ability machine under the root's 96, 8107C0: 99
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
	sequence runs, the unit not held, nothing calls it off). GGC_RA3_TOGGLE_FLOW_OLD=1: as before (the next state's time first,
	then the switch; the unit not held) */
//-------------------------------------------------------------------------------------------------
static Bool toggleFlowOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TOGGLE_FLOW_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// OpenCNC (rules 4, Route 1 R1-1 TOGGLE_STATUS_EXACT: 0x73F6E0 sets 25 NO_AUTO_ACQUIRE & 153 SPECIALABILITY_ACTIVE on non-INSTANT AI units,
/// 0x740440 sets 26 USING_ABILITY & 73 at Trigger, 0x773E10 clears 25/26/73/153 at Finish/abort while preserving state-owned statuses, E1 + E2)
static Bool toggleStatusExactOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TOGGLE_STATUS_EXACT_OLD");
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

/// (rules 4, R40D-5) status 73 while it unpacks or packs up (758730 / 774230)
static const char *const RA3_FLOW_STATUS = "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING";

/// (rules 4, R40D-5) GGC_RA3_TOGGLE_LOG=1: each step (prints only)
static Bool toggleLog()
{
	static const Bool on = getenv("GGC_RA3_TOGGLE_LOG") != nullptr && getenv("GGC_RA3_TOGGLE_LOG")[0] == '1';
	return on;
}

/// (rules 4, R40D-5) its commands are kept now, not run (AIUpdateInterface::aiDoCommand's gate: 77 / 93 / frozen)
static Bool ra3CommandsKeptNow( const Object *obj, const AIUpdateInterface *ai )
{
	static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	return (ignoreAI >= 0 && RA3WeaponStatuses::isOn(obj, ignoreAI)) || (leaving >= 0 && RA3WeaponStatuses::isOn(obj, leaving)) ||
	  ai->ra3FrozenNow();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E188 / E194 12-07, the playtest package: R48B-8, tog48; 7BBFD0 7BC19C-7BC213, E2 + E1; claude_docs/pkg_playtest_1207.md 2)
	the trigger modifier's frames at the trigger (7BBFD0 = the switch's moment, as ra3Triggered): the import's RA3TriggerModifierFrames
	(trunc(trunc(s) x 15): the Japanese transformers' 15) over the modifier's own Duration (ours 24 / 22 / 24; the pool's ATTRMOD_FRAMES
	not applied to it). -1 = its own: GGC_RA3_TRIGGER_MODDUR_OLD=1, not rules 4, or no key */
static Int ra3TriggerFrames( const RA3ToggleAbilityUpdateModuleData *d )
{
	if (d->m_ra3TriggerModFrames < 0 || !Pathfinder::ra3Rules4Game())
		return -1;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TRIGGER_MODDUR_OLD");
	return (old != nullptr && old[0] == '1') ? -1 : d->m_ra3TriggerModFrames;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::ra3Triggered()
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	if (d->m_triggerModifier.isNotEmpty())
		if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject()))
			pool->add(d->m_triggerModifier, ra3TriggerFrames(d));	// (rules 4, E188 / E194 12-07, R48B-8)
	if (SpecialPowerModuleInterface *spm = getObject()->getSpecialPowerModule(d->m_specialPowerTemplate))
		spm->markSpecialPowerTriggered(nullptr);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ToggleAbilityUpdate::ra3FlowPress( const SpecialPowerTemplate *sp )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	Object *obj = getObject();
	// (test5 f5866) pressed while unpacking or packing up: called off, then from the start. GGC_RA3_TOGGLE_PENDING_OLD=1: refused
	if (m_flowStage != RA3_FLOW_NONE)
	{
		if (GGC_LOGIC_ENV("GGC_RA3_TOGGLE_PENDING_OLD") && GGC_LOGIC_ENV("GGC_RA3_TOGGLE_PENDING_OLD")[0] == '1')
			return FALSE;
		ra3FlowEnd();
	}
	// (a state whose locomotors cannot be where it is: a Sea-wing over land stays in the air, as before)
	const Int next = (m_state + 1) % (Int)d->m_states.size();
	const Int nextSet = d->m_states[next].locomotorSet >= 0 ? d->m_states[next].locomotorSet
	  : d->m_states[m_state].locomotorSet >= 0 ? (Int)LOCOMOTORSET_NORMAL : -1;
	if (nextSet >= 0)
		if (const AIUpdateInterface *ai = obj->getAI())
			if (!ai->ra3LocomotorSetWorksHere((LocomotorSetType)nextSet))
				return FALSE;
	// (S-A4) handed over at the switch: one with no unpacking or packing time (the Sea-wing's)
	const Bool forceIdle = rauForceIdleOn(d);
	const Bool handOver = !forceIdle && d->m_handOver && AIUpdateInterface::ra3GiveBackNowOn() &&
	                      d->m_unpackFrames == 0 && d->m_packFrames == 0;
	AIUpdateInterface *ai = obj->getAI();
	if (ai != nullptr && !forceIdle && ra3KeepsOrder(d) && !handOver)
		ai->ra3StoreCommand();
	const Bool in96 = ai != nullptr && !obj->isEffectivelyDead() && obj->getContainedBy() == nullptr && !ra3CommandsKeptNow(obj, ai) &&
	  RA3Orders::aiDoSpecialPower(ai, RA3Orders::ORIGIN_ABILITY, sp->getID(), nullptr, CMD_FROM_AI);
	if (toggleLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: toggle pressed, %d to %d (unpack %u, pack %u, in 96 %d)\n", TheGameLogic->getFrame(),
		  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)m_state, (int)next, d->m_unpackFrames, d->m_packFrames, (int)in96);
	if (toggleStatusExactOn() && ai != nullptr && (d->m_abilityOptions[0] & (1u << 15)) == 0)
	{
		RA3WeaponStatuses::set(obj, "NO_AUTO_ACQUIRE", TRUE);
		RA3WeaponStatuses::set(obj, "SPECIALABILITY_ACTIVE", TRUE);
		ai->ra3ScanFreezeEdge();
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
	ra3FlowSwitch(next, handOver, TRUE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, R40D-5) 101 Trigger (7CB9A0: 7BBFD0's trigger, then the next state), then 102 Pack or the end */
void RA3ToggleAbilityUpdate::ra3FlowSwitch( Int next, Bool handOver, Bool atPress )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	Object *obj = getObject();
	if (m_flowStage == RA3_FLOW_UNPACK)
		obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_PACKING, MODELCONDITION_UNPACKING));
	ra3Triggered();
	switchTo(next);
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
	ra3FlowDone(handOver, atPress);
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, R40D-5) 103 Finish and 96's end (773E10): the model's PACKING / UNPACKING and 73 off; RECONSTITUTE: the kept command
	given back (at a press in this frame's AI update, before its machine, as before; after the packing up by the next one) */
void RA3ToggleAbilityUpdate::ra3FlowDone( Bool handOver, Bool atPress )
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
	// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) the switch handed the object to another AI module (switchTo: 7AF220 gave it the command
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
		ai->ra3HandOverCommand();	// (S-A4: 7AF220)
		return;
	}
	giveCommandBack();
	if (atPress && ai != nullptr && ra3KeepsOrder(d) && AIUpdateInterface::ra3GiveBackNowOn())
	{
		if (AIUpdateInterface::ra3GiveBackSegmentOn())
			ai->ra3WakeForGiveBack();
		else
			ai->ra3GiveStoredNow();
	}
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, R40D-5) called off (773E10's abort): the model's PACKING / UNPACKING and 73 off, no switch, nothing given back */
void RA3ToggleAbilityUpdate::ra3FlowEnd()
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
		const SpecialPowerTemplate *sp = t->getRA3ToggleAbilityUpdateModuleData()->m_specialPowerTemplate;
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
		const SpecialPowerTemplate *sp = t->getRA3ToggleAbilityUpdateModuleData()->m_specialPowerTemplate;
		if (t->m_flowStage != RA3_FLOW_NONE && sp != nullptr && sp->getID() == powerID)
			t->ra3FlowEnd();
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E187 12-07, the damage package: NBM-7): see the header */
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
		const SpecialPowerTemplate *sp = t->getRA3ToggleAbilityUpdateModuleData()->m_specialPowerTemplate;
		if (t->m_flowStage == RA3_FLOW_PACK && sp != nullptr && sp->getReloadTime() == 0)
			continue;
		if (toggleLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u: toggle called off by the cold\n", TheGameLogic->getFrame(),
				obj->getTemplate()->getName().str(), (unsigned)obj->getID());
		t->ra3FlowEnd();
		any = TRUE;
	}
	return any;
}
//-------------------------------------------------------------------------------------------------
/** (R5.13) unpacked or packed up: on to the state it was switching to */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ToggleAbilityUpdate::ra3UpdateBase()
{
	// OpenCNC (rules 4, R40D-5) the sequence's unpacking (then the switch) or packing up (then its command back) over
	if (m_flowStage != RA3_FLOW_NONE)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (getObject()->isEffectivelyDead())
		{
			ra3FlowEnd();
			return UPDATE_SLEEP_FOREVER;
		}
		if (now < m_flowEnd)
			return UPDATE_SLEEP(m_flowEnd - now);
		if (m_flowStage == RA3_FLOW_UNPACK)
			ra3FlowSwitch(m_flowNext, FALSE, FALSE);
		else
			ra3FlowDone(FALSE, FALSE);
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
	switchTo(next);
	giveCommandBack();	// (test11b T3 / T4)
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E153 12-05, package 9 Kirov: BHR-4; claude_docs/pkg9_1205.md) the update: the SwitchLocomotorUpdate's look
	at the health (hosted here, 7BC7D0's), then the unpacking / packing up as before; the sleep the sooner of both */
UpdateSleepTime RA3ToggleAbilityUpdate::update()
{
	ra3LocoStep();
	return ra3LocoSleep(ra3UpdateBase());
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E153 12-05, package 9 Kirov: BHR-4 / BHR-5 / R45C-6; 70B170 / 7AC2B0 E1 + E2) a state's Module list: each module
	it names woken the next frame entering it, asleep for good leaving it (the update interface's slot 3: 1 / 0x3FFFFFFF). Read of
	them: the LoseHealthUpdate (RA3LoseHealthUpdate::ra3ListWake; GGC_RA3_LOSEHEALTH_TICK_OLD=1: not) and the SwitchLocomotorUpdate,
	hosted here (no new module; GGC_RA3_SWITCHLOCO_OLD=1: not): woken, its set now (7AC2B0; the state's LOCOMOTOR: has put it on for
	the Kirov: its model condition, as before) and its first look the next frame; asleep, NORMAL now (applyState's for the Kirov), no
	more looks. STAND-IN: the look runs in this module's update (its own slot in the original) */
void RA3ToggleAbilityUpdate::ra3ListWake( Int state, Bool on )
{
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if (state < 0 || state >= (Int)states.size())
		return;
	const RA3ToggleAbilityUpdateModuleData::State &st = states[state];
	Object *obj = getObject();
	if (st.ra3WakeLoseHealth && RA3LoseHealthUpdate::ra3TickOn())
		RA3LoseHealthUpdate::ra3ListWake(obj, on);
	if (st.ra3SwitchSet < 0 || !ra3SwitchLocoOn())
		return;
	AIUpdateInterface *ai = obj->getAI();
	if (on)
	{
		if (ai != nullptr && st.locomotorSet < 0)
		{
			ai->chooseLocomotorSet((LocomotorSetType)st.ra3SwitchSet);
			ai->ra3WakeUpNow();
		}
		m_ra3LocoCheck = TheGameLogic->getFrame() + 1;
		setWakeFrame(obj, UPDATE_SLEEP(1));
	}
	else
	{
		if (ai != nullptr && st.locomotorSet < 0)
		{
			ai->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
			ai->ra3WakeUpNow();
		}
		m_ra3LocoCheck = 0;
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E153 12-05, package 9 Kirov: BHR-4; 7BC7D0 E1, 6D5BC0 E2) the look: MinimumHealth >= health / max health
	(0 with none) -> NORMAL now, no more looks (the toggle stays on, the burn goes on); else again in trunc(15 x UpdatePeriod) */
void RA3ToggleAbilityUpdate::ra3LocoStep()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3LocoCheck == 0 || now < m_ra3LocoCheck)
		return;
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	Object *obj = getObject();
	if (m_state < 0 || m_state >= (Int)states.size() || states[m_state].ra3SwitchSet < 0 || obj->isEffectivelyDead())
	{
		m_ra3LocoCheck = 0;
		return;
	}
	const RA3ToggleAbilityUpdateModuleData::State &st = states[m_state];
	const BodyModuleInterface *body = obj->getBodyModule();
	const Real maxHealth = body != nullptr ? body->getMaxHealth() : 0.0f;
	const Real ratio = maxHealth > 0.0f ? body->getHealth() / maxHealth : 0.0f;
	if (st.ra3SwitchMinHealth >= ratio)
	{
		if (AIUpdateInterface *ai = obj->getAI())
		{
			ai->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
			ai->ra3WakeUpNow();
		}
		m_ra3LocoCheck = 0;
		if (toggleLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u: switch locomotor: health %.4f <= %.4f, NORMAL\n", now,
			  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (double)ratio, (double)st.ra3SwitchMinHealth);
		return;
	}
	m_ra3LocoCheck = now + st.ra3SwitchFrames;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ToggleAbilityUpdate::ra3LocoSleep( UpdateSleepTime base ) const
{
	if (m_ra3LocoCheck == 0)
		return base;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt d = m_ra3LocoCheck > now ? m_ra3LocoCheck - now : 1;
	return (UnsignedInt)base < d ? base : UPDATE_SLEEP(d);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E228 12-11, the third cycle's L3: R49-25 (4)) TOGGLE_RELOAD_UNMADE's switch: TOGGLE_BIRTH_RELOAD's on (the weapons made
/// before the state 0's reload) and GGC_RA3_TOGGLE_RELOAD_UNMADE_OLD not 1
static Bool ra3ReloadUnmadeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TOGGLE_RELOAD_UNMADE_OLD");
	return RA3ToggleAbilityUpdate::ra3BirthReloadOn() && !(old != nullptr && old[0] == '1');
}

/// (E228, L3) TOGGLE_BIRTH_UNMADE's switch: TOGGLE_BIRTH_RELOAD's on and GGC_RA3_TOGGLE_BIRTH_UNMADE_OLD not 1
static Bool ra3BirthUnmadeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TOGGLE_BIRTH_UNMADE_OLD");
	return RA3ToggleAbilityUpdate::ra3BirthReloadOn() && !(old != nullptr && old[0] == '1');
}

/// (E228, L3) the weapon of obj's weapon set an entry names, its slot not taken yet (then taken); nullptr: the engine has not made it
static Weapon *ra3TakeMade(Object *obj, const AsciiString &name, Bool taken[WEAPONSLOT_COUNT], Int &slot)
{
	for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
		if (!taken[k])
			if (Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)k))
				if (w->getName() == name)
				{
					taken[k] = TRUE;
					slot = k;
					return w;
				}
	return nullptr;
}

/// (E228, L3: R49-25 (4)) the draw an entry the engine has not made takes entering its Reload: at a switch as Weapon::ra3ToggleReload (an
/// InstantLoadClip weapon's, one without a clip or without its own reload: none), at birth as Weapon::ra3StartNew's first (an aircraft's,
/// GGC_RA3_INSTANT_CLIP_OLD=1's, a Generals rule set's: none); its reload time drawn and dropped (WeaponTemplate::getClipReloadTimeForReload:
/// no draw for a fixed time). STAND-IN: no weapon object, its state not kept (the original's stays in its slot)
static void ra3UnmadeDraw(Object *obj, const AsciiString &name, Bool birth)
{
	const WeaponTemplate *t = TheWeaponStore != nullptr ? TheWeaponStore->findWeaponTemplate(name) : nullptr;
	// OpenCNC (rules 4, E253 12-14, BIRTH_RELOAD_ALL: R51A-8, 725830 reads neither AutoReloadsClip nor the aircraft, E2) at birth as
	// Weapon::ra3StartNew's (Weapon::ra3BirthReloads: with it on a RETURN_TO_BASE / NONE entry's and an aircraft's draws too; =1 as before); at
	// a switch as before (Weapon::ra3ToggleReload's: none without its own reload)
	if (t == nullptr || (birth ? !Weapon::ra3BirthReloads(t, obj) : (t->isRA3InstantLoadClip() || t->getClipSize() <= 0 || !t->getAutoReloadsClip())))
		return;
	const Int frames = t->getClipReloadTimeForReload(WeaponBonus());
	if (toggleLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: %s %s not made: its reload drawn (%d frames)\n", TheGameLogic->getFrame(),
		  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), birth ? "born," : "toggle,", name.str(), (int)frames);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E145 12-04, the weapon package one: BHR-1 / T26B-2 / T26B-3; claude_docs/wpnpkg_1204.md) 7CB660's tail jump to
	7A8420 (R45C-1 / R45C-2, E1 + E2; test26 W / J, E3): each switch, either way (and the state 0 put on as the unit is made), with
	ReloadAllWeaponsOnToggle (every toggle's but the Tesla trooper's) reloads every weapon of its unit from this frame
	(Weapon::ra3ToggleReload): the Peacekeeper's first shot 15-16 frames after its shield goes down, the Guardian's cannon 27-28
	after its painter is off, the Tank Bounty Hunter's reload begun again as it digs in and again as it comes out. One reloading or
	loaded already starts again (the original's bug B-1, kept: wpnpkg_1204.md). STAND-IN: the weapons of its weapon set now (the
	original's: every slot's every ordering, those not made yet made; ours makes new ones at a weapon set change, one without a
	clip no longer taking the one before's reload: WeaponSet::updateWeaponSet). GGC_RA3_TOGGLE_RELOAD_OLD=1: none, as before */
void RA3ToggleAbilityUpdate::ra3ReloadAll()
{
	if (!Weapon::ra3ToggleReloadOn() || !getRA3ToggleAbilityUpdateModuleData()->m_ra3ReloadAll)
		return;
	Object *obj = getObject();
	// OpenCNC (rules 4, E228 12-11, the third cycle's L3 TOGGLE_RELOAD_UNMADE: R49-25 (4), r49_result_C 2 (4); 79B860 -> 78B830 makes every
	// entry of its slots' data at the start, upgrades and statuses not looked at, and 7A8420 -> 79A980 reloads them all, E1 + E2; R47T3-12,
	// E3: the Hammer's 17 weapons, 5 draws a switch) every entry of its weapon slots in the original's order (RA3ReloadEntry): one of its
	// weapon set reloaded as before; one the engine has not made (another status's, an upgrade's) the draw its reload would take
	// (ra3UnmadeDraw; STAND-IN: the number only, the engine has no object for it, its state not kept); its weapon set's weapons no entry
	// names after them, as before. Not with GGC_RA3_TOGGLE_BIRTH_RELOAD_OLD=1 (its birth reload then comes before its weapons are made).
	// GGC_RA3_TOGGLE_RELOAD_UNMADE_OLD=1: the STAND-IN above, as before
	const std::vector<AsciiString> &ra3Entries = getRA3ToggleAbilityUpdateModuleData()->m_ra3ReloadEntries;
	if (ra3ReloadUnmadeOn() && !ra3Entries.empty())
	{
		Bool taken[WEAPONSLOT_COUNT] = {};
		std::vector<Weapon *> ra3ParkedTaken;	// (rules 4, E268 12-16, PARKED_STEP: the parked weapons an entry has reloaded)
		for (const AsciiString &name : ra3Entries)
		{
			Int slot = -1;
			if (Weapon *w = ra3TakeMade(obj, name, taken, slot))
			{
				w->ra3ToggleReload(obj);
				if (toggleLog())
					fprintf(stderr, "[ra3ability] frame %u %s %u: toggle reloads %s (entry, slot %d): next shot %u\n", TheGameLogic->getFrame(),
					  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), w->getName().str(), (int)slot, w->getPossibleNextShotFrame());
			}
			// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, 7AD200 keeps every weapon of the slots going;
			// R49-25 (4): 7A8420 reloads every entry) an entry not in its weapon set now but made before and parked (WEAPON_CACHE): that
			// weapon reloaded, its state kept (E253-D3's STAND-IN "the draw only" gone for it). GGC_RA3_PARKED_STEP_OLD=1: the draw only
			else if (Weapon *ra3P = obj->ra3ParkedTake(name, ra3ParkedTaken))
			{
				ra3P->ra3ToggleReload(obj);
				if (toggleLog())
					fprintf(stderr, "[ra3ability] frame %u %s %u: toggle reloads %s (entry, parked): next shot %u\n", TheGameLogic->getFrame(),
					  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), ra3P->getName().str(), ra3P->getPossibleNextShotFrame());
			}
			else
				ra3UnmadeDraw(obj, name, FALSE);
		}
		for (Int k = 0; k < WEAPONSLOT_COUNT; ++k)
			if (!taken[k])
				if (Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)k))
				{
					w->ra3ToggleReload(obj);
					if (toggleLog())
						fprintf(stderr, "[ra3ability] frame %u %s %u: toggle reloads %s (slot %d, no entry): next shot %u\n", TheGameLogic->getFrame(),
						  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), w->getName().str(), (int)k, w->getPossibleNextShotFrame());
				}
		return;
	}
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		if (Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)i))
		{
			w->ra3ToggleReload(obj);
			if (toggleLog())
				fprintf(stderr, "[ra3ability] frame %u %s %u: toggle reloads %s (slot %d): next shot %u\n", TheGameLogic->getFrame(),
				  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), w->getName().str(), (int)i, w->getPossibleNextShotFrame());
		}
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::onObjectCreated()
{
	m_state = 0;
	// RAU 1.0 E2: ToggleStatusSpecialAbilityUpdate::switchToState (0x007D42D0 -> 0x0070F460 -> 0x007BFC40)
	// activates state 0's AIUpdateModuleId and LocomotorSet on object creation.
	AIUpdateInterface *ra3NewAI = rauToggleOn() ? ra3StateAI(m_state) : nullptr;
	if (ra3NewAI == getObject()->getAI() || getObject()->getAI() == nullptr)
		ra3NewAI = nullptr;
	applyState(m_state, TRUE, ra3NewAI);
	// (rules 4, E153 12-05, BHR-4 / BHR-5; R45C-6 E1) the state 0 put on as it is made: the last state's list asleep, then state 0's
	ra3ListWake((Int)getRA3ToggleAbilityUpdateModuleData()->m_states.size() - 1, FALSE);
	ra3ListWake(m_state, TRUE);
	// OpenCNC (rules 4, E203 12-07, 8c TOGGLE_BIRTH_RELOAD) with it on, the state 0's reload once the weapons are made (ra3BirthReload)
	if (!ra3BirthReloadOn())
		ra3ReloadAll();    // (rules 4, E145 12-04, BHR-1: its state 0 put on as it is made, 7CB660 too; its weapons not made yet mostly)
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E203 12-07, 8c TOGGLE_BIRTH_RELOAD) see RA3ToggleAbilityUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool RA3ToggleAbilityUpdate::ra3BirthReloadOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TOGGLE_BIRTH_RELOAD_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3ToggleAbilityUpdate::ra3BirthReload( Object *obj )
{
	if (obj == nullptr || !ra3BirthReloadOn() || Weapon::ra3ScenarioLoadedClipsOn())
		return;
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	// OpenCNC (rules 4, E228 12-11, the third cycle's L3 TOGGLE_BIRTH_UNMADE: R49-25 (4), 79B860 -> 78B830 makes every entry at the start and
	// each new weapon enters its Reload (742470), E1 + E2; R47T3-11, E3: the Conscript's 4 draws in its frame, its AK47's and Molotov's
	// twice) before its state 0's reload, each entry the engine has not made the draw of its first Reload (ra3UnmadeDraw), in the entries'
	// order, once an object (its first toggle with entries). STAND-IN: after its weapon set's own first reloads (Weapon::ra3StartNew in
	// updateWeaponSet), not among them in the entries' order (the same order when they come first: the data's toggles' default weapons
	// are their slots' first); a toggle unit's only (the original's every unit's, 79B860: a weapons package's). Not with "loadclips"
	// (above). GGC_RA3_TOGGLE_BIRTH_UNMADE_OLD=1: none, as before
	if (ra3BirthUnmadeOn())
		for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
			if ((*m)->getModuleNameKey() == key)
			{
				const std::vector<AsciiString> &entries =
					static_cast<RA3ToggleAbilityUpdate *>(*m)->getRA3ToggleAbilityUpdateModuleData()->m_ra3ReloadEntries;
				if (entries.empty())
					continue;
				Bool taken[WEAPONSLOT_COUNT] = {};
				for (const AsciiString &name : entries)
				{
					Int slot = -1;
					if (ra3TakeMade(obj, name, taken, slot) == nullptr)
						ra3UnmadeDraw(obj, name, TRUE);
				}
				break;
			}
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
				fprintf(stderr, "[drawenter] f%u %u %s: born: its toggle's state 0 reload\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
					obj->getTemplate()->getName().str());
			static_cast<RA3ToggleAbilityUpdate *>(*m)->ra3ReloadAll();
		}
}

//-------------------------------------------------------------------------------------------------
/** Its special power: on to the next state (after the last, the first). */
//-------------------------------------------------------------------------------------------------
Bool RA3ToggleAbilityUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *,
	const Coord3D *, const Waypoint *, UnsignedInt commandOptions )	// (E226 12-11: the options named, DISABLED_TOGGLE_KEEP)
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || d->m_states.empty())
		return FALSE;
	// OpenCNC (rules 4, E226 12-11, the third cycle's L2: DISABLED_TOGGLE_KEEP; R49-24 (a), r49_result_C 1: 73F6E0 -> 71B6C0 makes the press
	// command 85 (source 2) with no disabled test, 787500 keeps it in the one slot like any command while the unit has a disabled type its
	// AI does not process, or 77 / 93 / the frozen time, E1 + E2) a press then: not switched, no ra3StoreCommand; kept as a power's order
	// (AIUpdateInterface::ra3KeepToggleOrder: the last one wins), pressed again through its module once given (ra3GiveKeptCommand). This
	// replaces, with the switch unset, TOGGLE_FLOW's STAND-IN below for a busy / frozen unit (switched at once, not put in 96).
	// GGC_RA3_DISABLED_TOGGLE_KEEP_OLD=1: as before
	if (AIUpdateInterface *ra3Ai = getObject()->getAI())
		if (ra3Ai->ra3KeepToggleOrder(specialPowerTemplate, commandOptions))
			return TRUE;
	// OpenCNC (rules 4, R40D-5 / R40D-17 / KP-5) the ability machine's way (ra3FlowPress). GGC_RA3_TOGGLE_FLOW_OLD=1: below, as before
	if (toggleFlowOn())
		return ra3FlowPress(specialPowerTemplate);
	// (R5.13) still unpacking or packing up. (2026-10-31, test5) the original takes the order: it calls the switch off and
	// stays in its state (the Rocket Angel toggled at f5822, f5860 and f5866, 6 frames into its 1 s packing up, and shot
	// the lockdown beam at f5898; ours refused the third, stayed with the missiles and fired them). Which of "calls it off"
	// or "switches at once, packs up after" the original does: IDA 10.e9. GGC_RA3_TOGGLE_PENDING_OLD=1: refused, as before
	const Bool pendingOld = GGC_LOGIC_ENV("GGC_RA3_TOGGLE_PENDING_OLD") && GGC_LOGIC_ENV("GGC_RA3_TOGGLE_PENDING_OLD")[0] == '1';
	if (m_pending >= 0)
	{
		if (pendingOld)
			return FALSE;
		m_pending = -1;
		getObject()->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_PACKING, MODELCONDITION_UNPACKING));
		if (d->m_triggerModifier.isNotEmpty())
			if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject()))
				pool->add(d->m_triggerModifier, ra3TriggerFrames(d));	// (rules 4, E188 / E194 12-07, R48B-8)
		if (SpecialPowerModuleInterface *spm = getObject()->getSpecialPowerModule(specialPowerTemplate))
			spm->markSpecialPowerTriggered(nullptr);
		return TRUE;
	}
	// (a state whose locomotors cannot be where it is: a Sea-wing over land stays in the air)
	const Int next = (m_state + 1) % (Int)d->m_states.size();
	const Int nextSet = d->m_states[next].locomotorSet >= 0 ? d->m_states[next].locomotorSet
		: d->m_states[m_state].locomotorSet >= 0 ? (Int)LOCOMOTORSET_NORMAL : -1;
	if (nextSet >= 0)
		if (const AIUpdateInterface *ai = getObject()->getAI())
			if (!ai->ra3LocomotorSetWorksHere((LocomotorSetType)nextSet))
				return FALSE;
	// (test11b T3 / T4) its command kept, given back once switched (giveCommandBack); (S-A4) handed over at once instead
	const Bool handOver = ra3HandsOver( d, next );
	if (ra3KeepsOrder(d) && !handOver)
		if (AIUpdateInterface *ai = getObject()->getAI())
			ai->ra3StoreCommand();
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
		switchTo(next);
		AIUpdateInterface *ai = getObject()->getAI();
		if (m_ra3Swapped)
		{
			// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) handed to another AI module in switchTo (7AF220): nothing more here
		}
		else if (handOver && ai != nullptr)
			ai->ra3HandOverCommand();	// (S-A4: 7AF220)
		else
		{
			giveCommandBack();
			// (S-A4; t33cE, E3: 7DA0D9 in the switch's frame) given back now when the gate lets it (STAND-IN: ours in the
			// message's segment, the original's in segments 3 / 4 of the same frame)
			if (ai != nullptr && ra3KeepsOrder(d) && AIUpdateInterface::ra3GiveBackNowOn())
			{
				// OpenCNC (rules 4, F-21b; R37-21 (b), E1: 7DA0D9 in the unit's AI update 7D9F10, 489, before its machine, 511;
				// t33cE, E3) left to its AI update, woken for this frame: after the commands' segment it runs this frame and gives
				// the command back before its machine (in its own AI update: at once). GGC_RA3_GIVEBACK_SEGMENT_OLD=1: at once here
				if (AIUpdateInterface::ra3GiveBackSegmentOn())
					ai->ra3WakeForGiveBack();
				else
					ai->ra3GiveStoredNow();
			}
		}
	}
	if (d->m_triggerModifier.isNotEmpty())
		if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject()))
			pool->add(d->m_triggerModifier, ra3TriggerFrames(d));	// (rules 4, E188 / E194 12-07, R48B-8)
	if (SpecialPowerModuleInterface *spm = getObject()->getSpecialPowerModule(specialPowerTemplate))
		spm->markSpecialPowerTriggered(nullptr);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferInt( &m_pending );
	xfer->xferUnsignedInt( &m_pendingFrame );
	// (rules 4, R40D-5) the sequence's step (none with GGC_RA3_TOGGLE_FLOW_OLD=1: as before)
	if (toggleFlowOn())
	{
		xfer->xferInt( &m_flowStage );
		xfer->xferInt( &m_flowNext );
		xfer->xferUnsignedInt( &m_flowEnd );
	}
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state
	* 2: (R5.13) the state it is unpacking / packing to, and when
	* 3: (rules 4, R40D-5) the sequence's step, the state it switches to once unpacked, when the step is over
	* 4: (rules 4, E153 12-05, BHR-4) when its SwitchLocomotorUpdate looks at the health next
	* 5: (rules 4, E168 12-06, FIRSTMODULE) nothing more: the object's AI module set by its state on load (loadPostProcess) */
//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 5;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	if (version >= 2)
	{
		xfer->xferInt( &m_pending );
		xfer->xferUnsignedInt( &m_pendingFrame );
	}
	if (version >= 3)
	{
		xfer->xferInt( &m_flowStage );
		xfer->xferInt( &m_flowNext );
		xfer->xferUnsignedInt( &m_flowEnd );
	}
	if (version >= 4)
		xfer->xferUnsignedInt( &m_ra3LocoCheck );	// (rules 4, E153 12-05, BHR-4)
	// (rules 4, E168 12-06, FIRSTMODULE) one saved before 5 had one AI module (its JetAIUpdate): that one stays the object's AI
	if (xfer->getXferMode() == XFER_LOAD)
		m_ra3LoadedOld = version < 5;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
	// (R10.10) the loaded state's script event (the drawable was made in the first state)
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if (m_state > 0 && m_state < (Int)states.size())
		RA3ObjectScripts::genericEvent(getObject(), states[m_state].luaEvent);
	// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) the object's AI module is the one its state names (the other asleep); saved before
	// version 5: the one it had then (not the marked first one, made now beside it)
	Object *obj = getObject();
	AIUpdateInterface *want = m_ra3LoadedOld ? nullptr : ra3StateAI(m_state);
	if (m_ra3LoadedOld && AIUpdateInterface::ra3FirstModuleOn())
		for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
			if (AIUpdateInterface *ai = (*m)->getAIUpdateInterface())
				if (!ai->ra3IsFirstAIModule())
					want = ai;
	if (want != nullptr && want != obj->getAI())
	{
		AIUpdateInterface *was = obj->getAI();
		want->ra3BecomeObjectsAI();
		if (was != nullptr)
			was->ra3SleepForGood();
	}
}
