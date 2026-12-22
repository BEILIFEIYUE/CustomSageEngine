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

#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/ClientUpdateModule.h"
#include "Common/ModelState.h"

#include <map>
#include <vector>

class Object;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3SoundSelectorClientUpdateModuleData : public ClientUpdateModuleData
{
public:
	struct Override
	{
		ModelConditionFlags required;
		ModelConditionFlags excluded;
		std::vector<AsciiString> reqUpgrades;
		std::vector<AsciiString> excUpgrades;
		Real chance = 1.0f;
		Bool hasChance = FALSE;
		Bool rerollEveryFrame = FALSE;
		Int voicePriorityOverride = 0;
		Bool hasVoicePriority = FALSE;
		std::map<AsciiString, AudioEventRTS> sounds;   ///< by kind
		std::map<AsciiString, AsciiString> evaEvents;  ///< by ThingTemplateEvaEventType (empty = NoEva)
	};
	std::vector<Override> m_overrides;

	RA3SoundSelectorClientUpdateModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SoundSelectorClientUpdate : public ClientUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SoundSelectorClientUpdate, "RA3SoundSelectorClientUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SoundSelectorClientUpdate, RA3SoundSelectorClientUpdateModuleData)

public:
	RA3SoundSelectorClientUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void clientUpdate() override {}

	/// a unit's sound of a kind (VoiceSelect, VoiceSelectUnderFire, SoundMoveStart...): the one an override that holds
	/// now gives, else its own (UnitSpecificSounds); nullptr when it has none
	static const AudioEventRTS *find(const Object *obj, const AsciiString &kind);

	/// ModelConditionEvaEventSelectorClientBehavior override lookup; returns TRUE if an active override maps `type`
	/// (`outEvent` is empty when suppressed via NoEva)
	static Bool findEva(const Object *obj, const char *type, AsciiString &outEvent);

	/// effective VoicePriority for `obj`, honoring active VoicePriorityOverride when present
	static Int voicePriorityOf(const Object *obj, Int basePriority);

	Bool checkOverrideRoll(size_t idx, const RA3SoundSelectorClientUpdateModuleData::Override &o) const;

private:
	mutable std::vector<Real> m_initialRolls;
};
