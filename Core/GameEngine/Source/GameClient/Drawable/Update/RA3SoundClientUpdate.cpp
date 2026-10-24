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

// FILE: RA3SoundClientUpdate.cpp /////////////////////////////////////////////////////////////////
// OpenCNC (Red Alert 3, R5.12): a unit's sounds by the model conditions of its drawable (RA3SoundClientUpdate.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h" // This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Module/RA3SoundClientUpdate.h"

#include "Common/AudioEventInfo.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Object.h"

namespace
{
/// model conditions by name, from this token to the end of the line
void conditionsFrom(INI *ini, const char *first, ModelConditionFlags &out)
{
	for (const char *token = first; token; token = ini->getNextTokenOrNull())
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName(token);
		if (bit >= 0)
			out.set((ModelConditionFlagType)bit);
	}
}

void parseLoopSound(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3AudioLoopClientUpdateModuleData *self = (RA3AudioLoopClientUpdateModuleData *)instance;
	RA3AudioLoopClientUpdateModuleData::Entry e;
	const char *token = ini->getNextTokenOrNull();
	if (token && strcmp(token, "NoSound") != 0)
		e.sound = token;
	self->m_entries.push_back(e);
}

void parseLoopFlags(INI *ini, void *instance, void * /*store*/, const void *userData)
{
	RA3AudioLoopClientUpdateModuleData *self = (RA3AudioLoopClientUpdateModuleData *)instance;
	if (self->m_entries.empty())
		throw INI_INVALID_DATA;
	RA3AudioLoopClientUpdateModuleData::Entry &e = self->m_entries.back();
	conditionsFrom(ini, ini->getNextTokenOrNull(), userData ? e.excluded : e.required);
}

void parseOverride(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3SoundSelectorClientUpdateModuleData *self = (RA3SoundSelectorClientUpdateModuleData *)instance;
	RA3SoundSelectorClientUpdateModuleData::Override o;
	ModelConditionFlags *into = &o.required;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		if (strcmp(token, "Required:") == 0)
			into = &o.required;
		else if (strcmp(token, "Excluded:") == 0)
			into = &o.excluded;
		else
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(token);
			if (bit >= 0)
				into->set((ModelConditionFlagType)bit);
		}
	}
	self->m_overrides.push_back(o);
}

void parseOverrideSound(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3SoundSelectorClientUpdateModuleData *self = (RA3SoundSelectorClientUpdateModuleData *)instance;
	if (self->m_overrides.empty())
		throw INI_INVALID_DATA;
	const char *kind = ini->getNextToken();
	const char *event = ini->getNextToken();
	AudioEventRTS sound;
	sound.setEventName(event);
	self->m_overrides.back().sounds[AsciiString(kind)] = sound;
}

/// an audio event's parts (Red Alert 3's Multisound: its subsounds; else itself) and whether each loops
void partsOf(const AsciiString &name, std::vector<std::pair<AsciiString, Bool> > &out, Int depth = 0)
{
	const AudioEventInfo *info = TheAudio ? TheAudio->findAudioEventInfo(name) : nullptr;
	if (!info)
		return;
	if (!info->m_subsounds.empty() && depth < 4)
	{
		for (size_t i = 0; i < info->m_subsounds.size(); ++i)
			if (info->m_subsounds[i] != name)
				partsOf(info->m_subsounds[i], out, depth + 1);
		return;
	}
	out.push_back(std::make_pair(name, BitIsSet(info->m_control, AC_LOOP) ? TRUE : FALSE));
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3PlaySoundParts(const AudioEventRTS &sound, std::vector<AudioHandle> *loops)
{
	if (!TheAudio || sound.getEventName().isEmpty())
		return;
	std::vector<std::pair<AsciiString, Bool> > parts;
	partsOf(sound.getEventName(), parts);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		AudioEventRTS part(sound);
		part.setEventName(parts[i].first);
		part.setAudioEventInfo(nullptr);
		const AudioHandle h = TheAudio->addAudioEvent(&part);
		if (loops && parts[i].second && h >= AHSV_FirstHandle)
			loops->push_back(h);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AudioLoopClientUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ClientUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] = {
		{"Sound", parseLoopSound, nullptr, 0},
		{"RequiredFlags", parseLoopFlags, nullptr, 0},
		{"ExcludedFlags", parseLoopFlags, (const void *)1, 0},
		{nullptr, nullptr, nullptr, 0}};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AudioLoopClientUpdate::RA3AudioLoopClientUpdate(Thing *thing, const ModuleData *moduleData) :
	ClientUpdateModule(thing, moduleData), m_current(-1)
{
}

//-------------------------------------------------------------------------------------------------
RA3AudioLoopClientUpdate::~RA3AudioLoopClientUpdate()
{
	stop();
}

//-------------------------------------------------------------------------------------------------
void RA3AudioLoopClientUpdate::stop()
{
	// the looping parts stop; a sound played once is left to finish
	for (size_t i = 0; i < m_loops.size(); ++i)
		if (TheAudio)
			TheAudio->removeAudioEvent(m_loops[i]);
	m_loops.clear();
	m_current = -1;
}

//-------------------------------------------------------------------------------------------------
void RA3AudioLoopClientUpdate::clientUpdate()
{
	const Drawable *draw = getDrawable();
	if (!draw || !TheAudio)
		return;
	const RA3AudioLoopClientUpdateModuleData *d = getRA3AudioLoopClientUpdateModuleData();
	// (1.1: with the conditions only the drawing uses: turning, firing or pre-attacking ...)
	const ModelConditionFlags now = draw->getDrawConditions();
	Int which = -1;
	for (size_t i = 0; i < d->m_entries.size(); ++i)
		if (now.testSetAndClear(d->m_entries[i].required, d->m_entries[i].excluded))
		{
			which = (Int)i;
			break;
		}
	if (which == m_current)
		return;
	stop();
	m_current = which;
	if (which < 0 || d->m_entries[which].sound.isEmpty())
		return;
	AudioEventRTS sound(d->m_entries[which].sound);
	sound.setDrawableID(draw->getID());
	RA3PlaySoundParts(sound, &m_loops);
}

//-------------------------------------------------------------------------------------------------
void RA3AudioLoopClientUpdate::crc(Xfer *xfer)
{
	ClientUpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
// what plays is worked out again after a load (nothing kept)
void RA3AudioLoopClientUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	ClientUpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AudioLoopClientUpdate::loadPostProcess()
{
	ClientUpdateModule::loadPostProcess();
	m_loops.clear();
	m_current = -1;
}

//-------------------------------------------------------------------------------------------------
void RA3SoundSelectorClientUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ClientUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] = {
		{"Override", parseOverride, nullptr, 0},
		{"Sound", parseOverrideSound, nullptr, 0},
		{nullptr, nullptr, nullptr, 0}};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SoundSelectorClientUpdate::RA3SoundSelectorClientUpdate(Thing *thing, const ModuleData *moduleData) :
	ClientUpdateModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3SoundSelectorClientUpdate::~RA3SoundSelectorClientUpdate()
{
}

//-------------------------------------------------------------------------------------------------
const AudioEventRTS *RA3SoundSelectorClientUpdate::find(const Object *obj, const AsciiString &kind)
{
	if (!obj || kind.isEmpty())
		return nullptr;
	if (const Drawable *draw = obj->getDrawable())
	{
		static const NameKeyType key = NAMEKEY("RA3SoundSelectorClientUpdate");
		const ModelConditionFlags &now = draw->getModelConditionFlags();
		for (ClientUpdateModule const **m = draw->getClientUpdateModules(); m && *m; ++m)
		{
			if ((*m)->getModuleNameKey() != key)
				continue;
			const RA3SoundSelectorClientUpdateModuleData *d =
				static_cast<const RA3SoundSelectorClientUpdate *>(*m)->getRA3SoundSelectorClientUpdateModuleData();
			for (size_t i = 0; i < d->m_overrides.size(); ++i)
			{
				const RA3SoundSelectorClientUpdateModuleData::Override &o = d->m_overrides[i];
				if (!now.testSetAndClear(o.required, o.excluded))
					continue;
				std::map<AsciiString, AudioEventRTS>::const_iterator it = o.sounds.find(kind);
				if (it != o.sounds.end())
					return &it->second;
			}
		}
	}
	const AudioEventRTS *own = obj->getTemplate()->getPerUnitSound(kind);
	return own && !own->getEventName().isEmpty() ? own : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3SoundSelectorClientUpdate::crc(Xfer *xfer)
{
	ClientUpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3SoundSelectorClientUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	ClientUpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3SoundSelectorClientUpdate::loadPostProcess()
{
	ClientUpdateModule::loadPostProcess();
}
