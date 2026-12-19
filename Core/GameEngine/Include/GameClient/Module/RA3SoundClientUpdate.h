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

// FILE: RA3SoundClientUpdate.h ///////////////////////////////////////////////////////////////////
// OpenCNC (Red Alert 3, R5.12): a unit's sounds by the model conditions of its drawable.
//
// RA3AudioLoopClientUpdate (Red Alert 3's ModelConditionAudioLoopClientBehavior): a sound while the model is in some
// conditions; the first entry whose conditions hold is the one (an entry without a sound: none), started when it
// becomes the one and stopped when it is no longer.
//
//   ClientUpdate = RA3AudioLoopClientUpdate ModuleTag_x
//     Sound = <audio event> | NoSound
//     RequiredFlags = <model conditions>     (of the Sound above)
//     ExcludedFlags = <model conditions>
//     Sound = ...
//   End
//
// RA3SoundSelectorClientUpdate (Red Alert 3's ModelConditionSoundSelectorClientBehavior): other voices and sounds
// while the model is in some conditions (the Riptide's on the water). find() gives a unit's sound of a kind: the first
// override that holds and has it, else its own (UnitSpecificSounds).
//
//   ClientUpdate = RA3SoundSelectorClientUpdate ModuleTag_x
//     Override = [Required: <model conditions>] [Excluded: <model conditions>]
//     Sound = <kind> <audio event>         (of the Override above: VoiceSelect, SoundMoveStart...)
//   End
//
// Client only: nothing here touches the logic.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/ClientUpdateModule.h"
#include "Common/GameAudio.h"
#include "Common/ModelState.h"

#include <map>
#include <vector>

class Drawable;
class Object;
class Thing;

/// plays a sound part by part (Red Alert 3's Multisound: each of its subsounds, with the sound's owner); the handles of
/// the looping parts go to loops (to stop them: TheAudio->removeAudioEvent each)
void RA3PlaySoundParts(const AudioEventRTS &sound, std::vector<AudioHandle> *loops);

/// Phase 4 LargeGroupAudioClientUpdate client hook (RA3AudioSettings4, 0-CRC)
extern void (*TheRA3LargeGroupAudioUpdate)(const Drawable *draw, const UnsignedInt *keys, size_t keyCount, UnsignedShort unitWeight, Bool active);

//-------------------------------------------------------------------------------------------------
class RA3AudioLoopClientUpdateModuleData : public ClientUpdateModuleData
{
public:
	struct Entry
	{
		AsciiString sound;            ///< empty: none
		ModelConditionFlags required;
		ModelConditionFlags excluded;
	};
	std::vector<Entry> m_entries;
	std::vector<UnsignedInt> m_largeGroupKeys;
	UnsignedShort m_largeGroupWeight = 1;

	RA3AudioLoopClientUpdateModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AudioLoopClientUpdate : public ClientUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AudioLoopClientUpdate, "RA3AudioLoopClientUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AudioLoopClientUpdate, RA3AudioLoopClientUpdateModuleData)

public:
	RA3AudioLoopClientUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void clientUpdate() override;

private:
	void stop();

	Int m_current;                      ///< the entry playing (-1: none)
	std::vector<AudioHandle> m_loops;   ///< its looping parts (a Multisound's subsounds each have their own)
	Bool m_registeredLargeGroup;        ///< registered in LargeGroupAudioMap driver
};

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
