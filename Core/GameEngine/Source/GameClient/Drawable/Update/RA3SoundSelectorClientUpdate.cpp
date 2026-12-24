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

#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioRandomValue.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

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
	if (!obj || !TheRA3UpgradeCenter || upName.isEmpty())
		return FALSE;
	const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter->findUpgrade(upName);
	if (!ut)
		return FALSE;
	if (RA3ObjectExtension::hasUpgrade(obj, ut))
		return TRUE;
	const Player *p = obj->getControllingPlayer();
	return p && RA3Player::of(p)->hasRA3UpgradeComplete(ut) ? TRUE : FALSE;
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

static Bool isSoundSelectorModuleKey(NameKeyType nk)
{
	static const NameKeyType kLegacy = NAMEKEY("RA3SoundSelectorClientUpdate");
	static const NameKeyType kMcSound = NAMEKEY("RA3ModelConditionSoundSelectorClientBehavior");
	static const NameKeyType kUpSound = NAMEKEY("RA3UpgradeSoundSelectorClientBehavior");
	static const NameKeyType kMcEva = NAMEKEY("RA3ModelConditionEvaEventSelectorClientBehavior");
	return nk == kLegacy || nk == kMcSound || nk == kUpSound || nk == kMcEva;
}

//-------------------------------------------------------------------------------------------------
const AudioEventRTS *RA3SoundSelectorClientUpdate::find(const Object *obj, const AsciiString &kind)
{
	if (!obj || kind.isEmpty())
		return nullptr;
	if (const Drawable *draw = obj->getDrawable())
	{
		const ModelConditionFlags &now = draw->getModelConditionFlags();
		for (ClientUpdateModule const **m = draw->getClientUpdateModules(); m && *m; ++m)
		{
			if (!isSoundSelectorModuleKey((*m)->getModuleNameKey()))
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
	const ModelConditionFlags &now = draw->getModelConditionFlags();
	const AsciiString kind(type);
	for (ClientUpdateModule const **m = draw->getClientUpdateModules(); m && *m; ++m)
	{
		if (!isSoundSelectorModuleKey((*m)->getModuleNameKey()))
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
		const ModelConditionFlags &now = draw->getModelConditionFlags();
		for (ClientUpdateModule const **m = draw->getClientUpdateModules(); m && *m; ++m)
		{
			if (!isSoundSelectorModuleKey((*m)->getModuleNameKey()))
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
