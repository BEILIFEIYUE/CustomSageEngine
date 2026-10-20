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

#define DEFINE_LOCOMOTORSET_NAMES

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

#include <cstring>

namespace
{
// State = NONE | STATUS:<name> CONDITION:<name> ARMOR:<name> MODIFIER:<name> SOUND:<name> ...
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
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ToggleAbilityUpdate::RA3ToggleAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData ), m_state(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3ToggleAbilityUpdate::~RA3ToggleAbilityUpdate()
{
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
		if (status >= 0)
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
	// (a state whose locomotors cannot be where it is: a Sea-wing over land stays in the air)
	const Int next = (m_state + 1) % (Int)d->m_states.size();
	const Int nextSet = d->m_states[next].locomotorSet >= 0 ? d->m_states[next].locomotorSet
		: d->m_states[m_state].locomotorSet >= 0 ? (Int)LOCOMOTORSET_NORMAL : -1;
	if (nextSet >= 0)
		if (const AIUpdateInterface *ai = getObject()->getAI())
			if (!ai->ra3LocomotorSetWorksHere((LocomotorSetType)nextSet))
				return FALSE;
	applyState(m_state, FALSE);
	m_state = next;
	applyState(m_state, TRUE);
	if (d->m_triggerModifier.isNotEmpty())
		if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject()))
			pool->add(d->m_triggerModifier);
	const AsciiString &sound = d->m_states[m_state].sound;
	if (sound.isNotEmpty() && TheAudio)
	{
		AudioEventRTS ev(sound);
		ev.setObjectID(getObject()->getID());
		TheAudio->addAudioEvent(&ev);
	}
	if (SpecialPowerModuleInterface *spm = getObject()->getSpecialPowerModule(specialPowerTemplate))
		spm->markSpecialPowerTriggered(nullptr);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state */
//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
}
