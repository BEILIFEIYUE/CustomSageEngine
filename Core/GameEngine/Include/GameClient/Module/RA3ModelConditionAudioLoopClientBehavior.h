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
#include "Common/GameAudio.h"
#include "Common/ModelState.h"

#include <vector>

class Drawable;
class Thing;

/// plays a sound part by part (Red Alert 3's Multisound: each of its subsounds, with the sound's owner); the handles of
/// the looping parts go to loops (to stop them: TheAudio->removeAudioEvent each)
void RA3PlaySoundParts(const AudioEventRTS &sound, std::vector<AudioHandle> *loops);

//-------------------------------------------------------------------------------------------------
// RA3ModelConditionAudioLoopClientBehavior -- 1:1 module for ModelConditionAudioLoopClientBehavior.xsd
//-------------------------------------------------------------------------------------------------
class RA3ModelConditionAudioLoopClientBehaviorModuleData : public ClientUpdateModuleData
{
public:
	struct Entry
	{
		AsciiString sound;            ///< empty: none
		ModelConditionFlags required;
		ModelConditionFlags excluded;
	};
	std::vector<Entry> m_entries;

	RA3ModelConditionAudioLoopClientBehaviorModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ModelConditionAudioLoopClientBehavior : public ClientUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ModelConditionAudioLoopClientBehavior, "RA3ModelConditionAudioLoopClientBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ModelConditionAudioLoopClientBehavior, RA3ModelConditionAudioLoopClientBehaviorModuleData)

public:
	RA3ModelConditionAudioLoopClientBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void clientUpdate() override;

private:
	void stop();

	Int m_current;                      ///< the entry playing (-1: none)
	std::vector<AudioHandle> m_loops;   ///< its looping parts
};
