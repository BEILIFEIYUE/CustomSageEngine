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
#include "Common/AudioRandomValue.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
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

void parseLargeGroupKey(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3AudioLoopClientUpdateModuleData *self = (RA3AudioLoopClientUpdateModuleData *)instance;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		const UnsignedInt key = (UnsignedInt)strtoul(token, nullptr, 10);
		if (key != 0)
			self->m_largeGroupKeys.push_back(key);
	}
}

void parseLargeGroupWeight(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3AudioLoopClientUpdateModuleData *self = (RA3AudioLoopClientUpdateModuleData *)instance;
	if (const char *token = ini->getNextTokenOrNull())
	{
		const int w = atoi(token);
		self->m_largeGroupWeight = (UnsignedShort)(w > 0 ? w : 1);
	}
}

void parseOverride(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3SoundSelectorClientUpdateModuleData *self = (RA3SoundSelectorClientUpdateModuleData *)instance;
	RA3SoundSelectorClientUpdateModuleData::Override o;
	enum Section { SEC_REQ_MC, SEC_EXC_MC, SEC_REQ_UP, SEC_EXC_UP };
	Section sec = SEC_REQ_MC;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		if (strcmp(token, "Required:") == 0)
			sec = SEC_REQ_MC;
		else if (strcmp(token, "Excluded:") == 0)
			sec = SEC_EXC_MC;
		else if (strcmp(token, "ReqUpgrade:") == 0)
			sec = SEC_REQ_UP;
		else if (strcmp(token, "ExcUpgrade:") == 0)
			sec = SEC_EXC_UP;
		else if (strcmp(token, "Chance:") == 0)
		{
			if (const char *v = ini->getNextTokenOrNull())
			{
				o.chance = (Real)atof(v);
				o.hasChance = TRUE;
			}
		}
		else if (strcmp(token, "Reroll:") == 0)
		{
			if (const char *v = ini->getNextTokenOrNull())
				o.rerollEveryFrame = atoi(v) != 0 ? TRUE : FALSE;
		}
		else if (strcmp(token, "Priority:") == 0)
		{
			if (const char *v = ini->getNextTokenOrNull())
			{
				o.voicePriorityOverride = atoi(v);
				o.hasVoicePriority = TRUE;
			}
		}
		else if (sec == SEC_REQ_UP)
			o.reqUpgrades.push_back(AsciiString(token));
		else if (sec == SEC_EXC_UP)
			o.excUpgrades.push_back(AsciiString(token));
		else
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(token);
			if (bit >= 0)
				(sec == SEC_EXC_MC ? o.excluded : o.required).set((ModelConditionFlagType)bit);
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

void parseOverrideEva(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3SoundSelectorClientUpdateModuleData *self = (RA3SoundSelectorClientUpdateModuleData *)instance;
	if (self->m_overrides.empty())
		throw INI_INVALID_DATA;
	const char *kind = ini->getNextToken();
	const char *event = ini->getNextToken();
	self->m_overrides.back().evaEvents[AsciiString(kind)] =
		(event && strcmp(event, "NoEva") != 0) ? AsciiString(event) : AsciiString::TheEmptyString;
}

Bool objectHasSelectorUpgrade(const Object *obj, const AsciiString &upName)
{
	if (!obj || !TheUpgradeCenter || upName.isEmpty())
		return FALSE;
	const UpgradeTemplate *ut = TheUpgradeCenter->findUpgrade(upName);
	if (!ut)
		return FALSE;
	if (obj->hasUpgrade(ut))
		return TRUE;
	const Player *p = obj->getControllingPlayer();
	return p && p->hasUpgradeComplete(ut) ? TRUE : FALSE;
}

Bool overrideMatchesObject(const Object *obj, const ModelConditionFlags &now,
                           const RA3SoundSelectorClientUpdate *inst, size_t idx,
                           const RA3SoundSelectorClientUpdateModuleData::Override &o)
{
	if (!now.testSetAndClear(o.required, o.excluded))
		return FALSE;
	for (size_t u = 0; u < o.reqUpgrades.size(); ++u)
		if (!objectHasSelectorUpgrade(obj, o.reqUpgrades[u]))
			return FALSE;
	for (size_t u = 0; u < o.excUpgrades.size(); ++u)
		if (objectHasSelectorUpgrade(obj, o.excUpgrades[u]))
			return FALSE;
	if (o.hasChance && inst && !inst->checkOverrideRoll(idx, o))
		return FALSE;
	return TRUE;
}

/// an audio event's parts (Red Alert 3's Multisound: its subsounds, honoring PLAY_ONE, LOOP & per-subsound overrides; else itself)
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
void (*TheRA3LargeGroupAudioUpdate)(const Drawable *draw, const UnsignedInt *keys, size_t keyCount, UnsignedShort unitWeight, Bool active) = nullptr;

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
void RA3AudioLoopClientUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ClientUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] = {
		{"Sound", parseLoopSound, nullptr, 0},
		{"RequiredFlags", parseLoopFlags, nullptr, 0},
		{"ExcludedFlags", parseLoopFlags, (const void *)1, 0},
		{"LargeGroupKey", parseLargeGroupKey, nullptr, 0},
		{"LargeGroupWeight", parseLargeGroupWeight, nullptr, 0},
		{nullptr, nullptr, nullptr, 0}};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AudioLoopClientUpdate::RA3AudioLoopClientUpdate(Thing *thing, const ModuleData *moduleData) :
	ClientUpdateModule(thing, moduleData), m_current(-1), m_registeredLargeGroup(FALSE)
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
	if (m_registeredLargeGroup)
	{
		if (TheRA3LargeGroupAudioUpdate)
			TheRA3LargeGroupAudioUpdate(getDrawable(), nullptr, 0, 0, FALSE);
		m_registeredLargeGroup = FALSE;
	}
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
	if (!d->m_largeGroupKeys.empty() && TheRA3LargeGroupAudioUpdate)
	{
		TheRA3LargeGroupAudioUpdate(draw, d->m_largeGroupKeys.data(), d->m_largeGroupKeys.size(), d->m_largeGroupWeight, TRUE);
		m_registeredLargeGroup = TRUE;
	}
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
	m_registeredLargeGroup = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3SoundSelectorClientUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ClientUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] = {
		{"Override", parseOverride, nullptr, 0},
		{"Sound", parseOverrideSound, nullptr, 0},
		{"Eva", parseOverrideEva, nullptr, 0},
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
Bool RA3SoundSelectorClientUpdate::checkOverrideRoll(size_t idx, const RA3SoundSelectorClientUpdateModuleData::Override &o) const
{
	if (!o.hasChance)
		return TRUE;
	if (o.chance <= 0.0f)
		return FALSE;
	if (o.chance >= 1.0f)
		return TRUE;
	if (o.rerollEveryFrame)
		return GameClientRandomValueReal(0.0f, 1.0f) <= o.chance ? TRUE : FALSE;
	if (m_initialRolls.size() <= idx)
	{
		const size_t oldSize = m_initialRolls.size();
		m_initialRolls.resize(idx + 1, -1.0f);
		for (size_t k = oldSize; k <= idx; ++k)
			m_initialRolls[k] = GameClientRandomValueReal(0.0f, 1.0f);
	}
	else if (m_initialRolls[idx] < 0.0f)
	{
		m_initialRolls[idx] = GameClientRandomValueReal(0.0f, 1.0f);
	}
	return m_initialRolls[idx] <= o.chance ? TRUE : FALSE;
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
			const RA3SoundSelectorClientUpdate *inst = static_cast<const RA3SoundSelectorClientUpdate *>(*m);
			const RA3SoundSelectorClientUpdateModuleData *d = inst->getRA3SoundSelectorClientUpdateModuleData();
			for (size_t i = 0; i < d->m_overrides.size(); ++i)
			{
				const RA3SoundSelectorClientUpdateModuleData::Override &o = d->m_overrides[i];
				if (!overrideMatchesObject(obj, now, inst, i, o))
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
Bool RA3SoundSelectorClientUpdate::findEva(const Object *obj, const char *type, AsciiString &outEvent)
{
	if (!obj || !type || !*type)
		return FALSE;
	const Drawable *draw = obj->getDrawable();
	if (!draw)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3SoundSelectorClientUpdate");
	const ModelConditionFlags &now = draw->getModelConditionFlags();
	const AsciiString kind(type);
	for (ClientUpdateModule const **m = draw->getClientUpdateModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		const RA3SoundSelectorClientUpdate *inst = static_cast<const RA3SoundSelectorClientUpdate *>(*m);
		const RA3SoundSelectorClientUpdateModuleData *d = inst->getRA3SoundSelectorClientUpdateModuleData();
		for (size_t i = 0; i < d->m_overrides.size(); ++i)
		{
			const RA3SoundSelectorClientUpdateModuleData::Override &o = d->m_overrides[i];
			if (o.evaEvents.empty() || !overrideMatchesObject(obj, now, inst, i, o))
				continue;
			std::map<AsciiString, AsciiString>::const_iterator it = o.evaEvents.find(kind);
			if (it != o.evaEvents.end())
			{
				outEvent = it->second;
				return TRUE;
			}
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Int RA3SoundSelectorClientUpdate::voicePriorityOf(const Object *obj, Int basePriority)
{
	if (!obj)
		return basePriority;
	if (const Drawable *draw = obj->getDrawable())
	{
		static const NameKeyType key = NAMEKEY("RA3SoundSelectorClientUpdate");
		const ModelConditionFlags &now = draw->getModelConditionFlags();
		for (ClientUpdateModule const **m = draw->getClientUpdateModules(); m && *m; ++m)
		{
			if ((*m)->getModuleNameKey() != key)
				continue;
			const RA3SoundSelectorClientUpdate *inst = static_cast<const RA3SoundSelectorClientUpdate *>(*m);
			const RA3SoundSelectorClientUpdateModuleData *d = inst->getRA3SoundSelectorClientUpdateModuleData();
			for (size_t i = 0; i < d->m_overrides.size(); ++i)
			{
				const RA3SoundSelectorClientUpdateModuleData::Override &o = d->m_overrides[i];
				if (!o.hasVoicePriority || !overrideMatchesObject(obj, now, inst, i, o))
					continue;
				return o.voicePriorityOverride;
			}
		}
	}
	return basePriority;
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
