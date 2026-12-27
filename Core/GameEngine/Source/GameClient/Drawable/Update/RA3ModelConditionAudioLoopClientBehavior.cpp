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

#include "PreRTS.h"

#include "GameClient/Module/RA3ModelConditionAudioLoopClientBehavior.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioRandomValue.h"
#include "Common/INI.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/RA3Pathfinder.h"

#include <cstdlib>

namespace
{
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
	RA3ModelConditionAudioLoopClientBehaviorModuleData *self = (RA3ModelConditionAudioLoopClientBehaviorModuleData *)instance;
	RA3ModelConditionAudioLoopClientBehaviorModuleData::Entry e;
	const char *token = ini->getNextTokenOrNull();
	if (token && strcmp(token, "NoSound") != 0)
		e.sound = token;
	self->m_entries.push_back(e);
}

void parseLoopFlags(INI *ini, void *instance, void * /*store*/, const void *userData)
{
	RA3ModelConditionAudioLoopClientBehaviorModuleData *self = (RA3ModelConditionAudioLoopClientBehaviorModuleData *)instance;
	if (self->m_entries.empty())
		throw INI_INVALID_DATA;
	RA3ModelConditionAudioLoopClientBehaviorModuleData::Entry &e = self->m_entries.back();
	conditionsFrom(ini, ini->getNextTokenOrNull(), userData ? e.excluded : e.required);
}

void expandSoundParts(const AudioEventRTS &base, std::vector<std::pair<AudioEventRTS, Bool> > &out, Int depth = 0)
{
	const AsciiString &name = base.getEventName();
	const AudioEventInfo *info = TheAudio ? TheAudio->findAudioEventInfo(name) : nullptr;
	if (!info)
		return;
	base.setAudioEventInfo(info);
	const Real playPct = base.getEffectivePlayPercent();
	if (!base.getIsLogicalAudio() && playPct < 1.0f &&
	    (playPct <= 0.0f || GameAudioRandomValueReal(0.0f, 0.9999f) >= playPct))
		return;

	if (!info->m_subsoundEntries.empty() && depth < 4)
	{
		const Bool parentLoops = (BitIsSet(info->m_control, AC_LOOP) || base.isForcedLoop()) ? TRUE : FALSE;
		if (BitIsSet(info->m_control, AC_PLAY_ONE))
		{
			const size_t n = info->m_subsoundEntries.size();
			Int picked = 0;
			if (n > 1)
			{
				UnsignedInt total = 0;
				size_t posCount = 0;
				for (size_t i = 0; i < n; ++i)
				{
					const UnsignedInt w = info->m_subsoundEntries[i].m_weight;
					if (w > 0)
						++posCount;
					if (static_cast<Int>(i) != info->m_lastMultisoundIndex)
						total += w;
				}
				const Int avoid = (posCount > 1 && total > 0) ? info->m_lastMultisoundIndex : -1;
				if (avoid < 0)
				{
					total = 0;
					for (size_t i = 0; i < n; ++i)
						total += info->m_subsoundEntries[i].m_weight;
				}
				if (total > 0)
				{
					UnsignedInt roll = static_cast<UnsignedInt>(GameAudioRandomValue(0, static_cast<Int>(total) - 1));
					for (size_t i = 0; i < n; ++i)
					{
						if (static_cast<Int>(i) == avoid)
							continue;
						const UnsignedInt w = info->m_subsoundEntries[i].m_weight;
						if (roll < w)
						{
							picked = static_cast<Int>(i);
							break;
						}
						roll -= w;
					}
				}
				else
				{
					picked = GameAudioRandomValue(0, static_cast<Int>(n) - 1);
					if (picked == info->m_lastMultisoundIndex)
						picked = (picked + 1) % static_cast<Int>(n);
				}
			}
			info->m_lastMultisoundIndex = picked;
			const MultisoundSubsoundEntry &entry = info->m_subsoundEntries[static_cast<size_t>(picked)];
			if (entry.m_name != name)
			{
				AudioEventRTS part(base);
				part.setEventName(entry.m_name);
				part.setAudioEventInfo(nullptr);
				part.applySubsoundOverrides(entry, parentLoops);
				expandSoundParts(part, out, depth + 1);
			}
			return;
		}
		for (size_t i = 0; i < info->m_subsoundEntries.size(); ++i)
		{
			const MultisoundSubsoundEntry &entry = info->m_subsoundEntries[i];
			if (entry.m_name == name)
				continue;
			AudioEventRTS part(base);
			part.setEventName(entry.m_name);
			part.setAudioEventInfo(nullptr);
			part.applySubsoundOverrides(entry, parentLoops);
			expandSoundParts(part, out, depth + 1);
		}
		return;
	}
	if (!info->m_subsounds.empty() && depth < 4)
	{
		for (size_t i = 0; i < info->m_subsounds.size(); ++i)
			if (info->m_subsounds[i] != name)
			{
				AudioEventRTS part(base);
				part.setEventName(info->m_subsounds[i]);
				part.setAudioEventInfo(nullptr);
				expandSoundParts(part, out, depth + 1);
			}
		return;
	}
	const Bool loops = (BitIsSet(info->m_control, AC_LOOP) || base.isForcedLoop()) ? TRUE : FALSE;
	out.push_back(std::make_pair(base, loops));
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3PlaySoundParts(const AudioEventRTS &sound, std::vector<AudioHandle> *loops)
{
	if (!TheAudio || sound.getEventName().isEmpty())
		return;
	std::vector<std::pair<AudioEventRTS, Bool> > parts;
	expandSoundParts(sound, parts);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		const AudioHandle h = TheAudio->addAudioEvent(&parts[i].first);
		if (loops && parts[i].second && h >= AHSV_FirstHandle)
			loops->push_back(h);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ModelConditionAudioLoopClientBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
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
RA3ModelConditionAudioLoopClientBehavior::RA3ModelConditionAudioLoopClientBehavior(Thing *thing, const ModuleData *moduleData)
	: ClientUpdateModule(thing, moduleData), m_current(-1)
{
}

//-------------------------------------------------------------------------------------------------
RA3ModelConditionAudioLoopClientBehavior::~RA3ModelConditionAudioLoopClientBehavior()
{
	stop();
}

//-------------------------------------------------------------------------------------------------
void RA3ModelConditionAudioLoopClientBehavior::stop()
{
	for (size_t i = 0; i < m_loops.size(); ++i)
		if (TheAudio)
			TheAudio->removeAudioEvent(m_loops[i]);
	m_loops.clear();
	m_current = -1;
}

//-------------------------------------------------------------------------------------------------
void RA3ModelConditionAudioLoopClientBehavior::clientUpdate()
{
	const Drawable *draw = getDrawable();
	if (!draw || !TheAudio)
		return;
	const RA3ModelConditionAudioLoopClientBehaviorModuleData *d = getRA3ModelConditionAudioLoopClientBehaviorModuleData();
	const ModelConditionFlags now = RA3DrawableExtension::getDrawConditions(draw);
	Int which = -1;
	for (size_t i = 0; i < d->m_entries.size(); ++i)
		if (now.testSetAndClear(d->m_entries[i].required, d->m_entries[i].excluded))
		{
			which = (Int)i;
			break;
		}
	if (which == m_current)
		return;
	// (877B60, E1) it asks for the sound: the same one for other conditions goes on. GGC_RA3_LOOP_SAME_SOUND_OLD=1: it begins again
	static const Bool s_old = getenv("GGC_RA3_LOOP_SAME_SOUND_OLD") != nullptr && getenv("GGC_RA3_LOOP_SAME_SOUND_OLD")[0] == '1';
	if (!s_old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && which >= 0 && m_current >= 0 &&
		d->m_entries[which].sound == d->m_entries[m_current].sound)
	{
		m_current = which;
		return;
	}
	// (877B60) another entry, the same sound: it goes on
	const AsciiString none, &before = m_current >= 0 ? d->m_entries[m_current].sound : none, &after = which >= 0 ? d->m_entries[which].sound : none;
	static const char *old = getenv("GGC_RA3_LOOP_SAME_SOUND_OLD");
	if (before == after && Sage::isRedAlert3Family() && !(old && old[0] == '1'))
	{
		m_current = which;
		return;
	}
	for (size_t i = 0; i < m_loops.size(); ++i)
		if (TheAudio)
			TheAudio->removeAudioEvent(m_loops[i]);
	m_loops.clear();
	m_current = which;
	if (which < 0 || d->m_entries[which].sound.isEmpty())
		return;
	AudioEventRTS sound(d->m_entries[which].sound);
	sound.setDrawableID(draw->getID());
	RA3PlaySoundParts(sound, &m_loops);
}

//-------------------------------------------------------------------------------------------------
void RA3ModelConditionAudioLoopClientBehavior::crc(Xfer *xfer)
{
	ClientUpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ModelConditionAudioLoopClientBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	ClientUpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ModelConditionAudioLoopClientBehavior::loadPostProcess()
{
	ClientUpdateModule::loadPostProcess();
	m_loops.clear();
	m_current = -1;
}
