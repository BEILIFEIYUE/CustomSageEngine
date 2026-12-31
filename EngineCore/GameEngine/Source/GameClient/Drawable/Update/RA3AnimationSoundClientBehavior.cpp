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

#include "GameClient/Module/RA3AnimationSoundClientBehavior.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageSettings/SageAudioSettings.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Object.h"

#include <algorithm>

namespace
{
Real calcAudioEventMaxPossibleRange(const AsciiString &eventName, int depth)
{
	if (depth > 4 || !TheAudio || eventName.isEmpty())
		return 0.0f;
	const AudioEventInfo *info = TheAudio->findAudioEventInfo(eventName);
	if (!info)
		return 0.0f;
	Real best = info->m_maxDistance + std::max(0.0f, info->m_maxRangeShiftMax);
	for (size_t i = 0; i < info->m_subsoundEntries.size(); ++i)
	{
		const Real sub = calcAudioEventMaxPossibleRange(info->m_subsoundEntries[i].m_name, depth + 1);
		if (sub > best)
			best = sub;
	}
	if (info->m_subsoundEntries.empty())
	{
		for (size_t i = 0; i < info->m_subsounds.size(); ++i)
		{
			const Real sub = calcAudioEventMaxPossibleRange(info->m_subsounds[i], depth + 1);
			if (sub > best)
				best = sub;
		}
	}
	return best;
}

Real getModuleMaxUpdateRangeSq(const RA3AnimationSoundClientBehaviorModuleData *d)
{
	if (!d)
		return 0.0f;
	if (d->m_cachedMaxRangeSq >= 0.0f)
		return d->m_cachedMaxRangeSq;
	// 0x879B50: maxRange = max over entries of entry->maxPossibleRange, clamped by MaxUpdateRangeCap when > 0.
	Real maxRange = 0.0f;
	for (size_t i = 0; i < d->m_entries.size(); ++i)
	{
		const Real r = calcAudioEventMaxPossibleRange(d->m_entries[i].sound, 0);
		if (r > maxRange)
			maxRange = r;
	}
	if (d->m_maxUpdateRangeCap > 0.0f && maxRange > d->m_maxUpdateRangeCap)
		maxRange = d->m_maxUpdateRangeCap;
	d->m_cachedMaxRangeSq = maxRange * maxRange;
	return d->m_cachedMaxRangeSq;
}

Real dist3DSq(const Coord3D &a, const Coord3D &b)
{
	const Real dx = a.x - b.x;
	const Real dy = a.y - b.y;
	const Real dz = a.z - b.z;
	return dx * dx + dy * dy + dz * dz;
}

void parseAnimSoundEntry(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3AnimationSoundClientBehaviorModuleData *self = static_cast<RA3AnimationSoundClientBehaviorModuleData *>(instance);
	const char *sndTok = ini->getNextTokenOrNull();
	const char *animTok = ini->getNextTokenOrNull();
	if (!sndTok || !animTok)
		return;
	RA3AnimationSoundClientBehaviorModuleData::Entry e;
	e.sound = sndTok;
	e.anim = (UnsignedInt)strtoul(animTok[0] == '#' ? animTok + 1 : animTok, nullptr, 16);
	enum Mode { MODE_FRAMES, MODE_REQ, MODE_EXC } mode = MODE_FRAMES;
	for (const char *tok = ini->getNextTokenOrNull(); tok; tok = ini->getNextTokenOrNull())
	{
		if (strcmp(tok, "Required:") == 0)
			mode = MODE_REQ;
		else if (strcmp(tok, "Excluded:") == 0)
			mode = MODE_EXC;
		else if (strcmp(tok, "Frames:") == 0)
			mode = MODE_FRAMES;
		else if (mode == MODE_FRAMES)
			e.frames.push_back(atoi(tok));
		else
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(tok);
			if (bit >= 0)
				(mode == MODE_EXC ? e.excluded : e.required).set((ModelConditionFlagType)bit);
		}
	}
	if (!e.sound.isEmpty() && e.anim != 0 && !e.frames.empty())
		self->m_entries.push_back(std::move(e));
}
}

//-------------------------------------------------------------------------------------------------
void RA3AnimationSoundClientBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ClientUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] = {
		{"MaxUpdateRangeCap", INI::parseReal, nullptr, offsetof(RA3AnimationSoundClientBehaviorModuleData, m_maxUpdateRangeCap)},
		{"AnimSound", parseAnimSoundEntry, nullptr, 0},
		{nullptr, nullptr, nullptr, 0}};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AnimationSoundClientBehavior::RA3AnimationSoundClientBehavior(Thing *thing, const ModuleData *moduleData)
	: ClientUpdateModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3AnimationSoundClientBehavior::~RA3AnimationSoundClientBehavior()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3AnimationSoundClientBehavior::notifyAnimationFrames(const Drawable *draw, UnsignedInt animId, const ModelConditionFlags &now,
	Real fromFrame, Real toFrame, Bool wrapped)
{
	if (!draw)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3AnimationSoundClientBehavior");
	Bool anyModule = FALSE;
	for (ClientUpdateModule const **m = draw->getClientUpdateModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		anyModule = TRUE;
		if (!TheAudio || animId == 0)
			continue;
		const RA3AnimationSoundClientBehavior *inst = static_cast<const RA3AnimationSoundClientBehavior *>(*m);
		const RA3AnimationSoundClientBehaviorModuleData *d = inst->getRA3AnimationSoundClientBehaviorModuleData();

		// 0x879C50: skip hidden drawables and drawables outside MaxUpdateRangeCap / entry maxPossibleRange from Volume Mic.
		const Bool ra3AudioOn = RA3AudioEngine::isActive();
		Bool rangeCulled = FALSE;
		if (ra3AudioOn)
		{
			if (draw->isDrawableEffectivelyHidden())
				rangeCulled = TRUE;
			else if (const Coord3D *micPos = TheAudio->getListenerPosition())
			{
				const Real maxRangeSq = getModuleMaxUpdateRangeSq(d);
				const Coord3D *drawPos = draw->getPosition();
				if (drawPos == nullptr || dist3DSq(*micPos, *drawPos) > maxRangeSq)
				{
					const Object *obj = draw->getObject();
					const Coord3D *objPos = obj ? obj->getPosition() : nullptr;
					if (objPos == nullptr || dist3DSq(*micPos, *objPos) > maxRangeSq)
						rangeCulled = TRUE;
				}
			}
		}

		for (size_t i = 0; i < d->m_entries.size(); ++i)
		{
			const RA3AnimationSoundClientBehaviorModuleData::Entry &s = d->m_entries[i];
			if (s.anim != animId || !now.testSetAndClear(s.required, s.excluded))
				continue;
			for (size_t fi = 0; fi < s.frames.size(); ++fi)
			{
				const Real ff = (Real)s.frames[fi];
				const Bool passed = wrapped ? (ff > fromFrame || ff <= toFrame) : (ff > fromFrame && ff <= toFrame);
				if (!passed)
					continue;
				if (rangeCulled)
				{
					RA3AudioEngine::noteAnimationSoundCulled();
					break;
				}
				RA3AudioEngine::noteAnimationSoundPlayed();
				AudioEventRTS sound(s.sound);
				sound.setDrawableID(draw->getID());
				TheAudio->addAudioEvent(&sound);
				break;
			}
		}
	}
	return anyModule;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AnimationSoundClientBehavior::triggerFirstEntryForTest(const Drawable *draw, Real fromFrame, Real toFrame)
{
	if (!draw)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3AnimationSoundClientBehavior");
	for (ClientUpdateModule const **m = draw->getClientUpdateModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		const RA3AnimationSoundClientBehavior *inst = static_cast<const RA3AnimationSoundClientBehavior *>(*m);
		const RA3AnimationSoundClientBehaviorModuleData *d = inst->getRA3AnimationSoundClientBehaviorModuleData();
		if (d && !d->m_entries.empty())
			return notifyAnimationFrames(draw, d->m_entries[0].anim, d->m_entries[0].required, fromFrame, toFrame, FALSE);
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3AnimationSoundClientBehavior::crc(Xfer *xfer)
{
	ClientUpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AnimationSoundClientBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	ClientUpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AnimationSoundClientBehavior::loadPostProcess()
{
	ClientUpdateModule::loadPostProcess();
}
