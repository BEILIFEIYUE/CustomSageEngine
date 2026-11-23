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

#define DEFINE_LOCOMOTORSET_NAMES

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// (the BUSY package, B4) parseAbilityOptions, optParseOn
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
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
		{ "AbilityOptions", RA3SpecialAbilityUpdateModuleData::parseAbilityOptions, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_abilityOptions) },	// (the BUSY package, B4)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ToggleAbilityUpdate::RA3ToggleAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData ), m_state(0), m_pending(-1), m_pendingFrame(0)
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
/** A state's statuses, model conditions, armor set and attribute modifier on (entering it) or off (leaving it). */
//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::applyState( Int state, Bool on )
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
	if (st.locomotorSet >= 0)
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
	applyState(m_state, FALSE);
	m_state = next;
	applyState(m_state, TRUE);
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
/** (R5.13) unpacked or packed up: on to the state it was switching to */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ToggleAbilityUpdate::update()
{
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
void RA3ToggleAbilityUpdate::onObjectCreated()
{
	m_state = 0;
	applyState(m_state, TRUE);
}

//-------------------------------------------------------------------------------------------------
/** Its special power: on to the next state (after the last, the first). */
//-------------------------------------------------------------------------------------------------
Bool RA3ToggleAbilityUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || d->m_states.empty())
		return FALSE;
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
				pool->add(d->m_triggerModifier);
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
		if (handOver && ai != nullptr)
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
			pool->add(d->m_triggerModifier);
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
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state
	* 2: (R5.13) the state it is unpacking / packing to, and when */
//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	if (version >= 2)
	{
		xfer->xferInt( &m_pending );
		xfer->xferUnsignedInt( &m_pendingFrame );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
	// (R10.10) the loaded state's script event (the drawable was made in the first state)
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if (m_state > 0 && m_state < (Int)states.size())
		RA3ObjectScripts::genericEvent(getObject(), states[m_state].luaEvent);
}
