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
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"

namespace
{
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
