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

// CC3LargeGroupAudioUpdate.cpp -- Command & Conquer 3 1.9 LargeGroupAudioUpdate
// (0x66FFD3, 0x643673, 0x6208CB, 0x5C737C, 0x6015FB).

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetStream.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Module/RA3LargeGroupAudioClientUpdate.h"
#include "GameLogic/Module/CC3LargeGroupAudioUpdate.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void CC3LargeGroupAudioUpdateModuleData::parseKeyAppend(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<UnsignedInt> *keys = static_cast<std::vector<UnsignedInt> *>(store);
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (tok[0] == '#' || (tok[0] == '0' && (tok[1] == 'x' || tok[1] == 'X')))
			keys->push_back((UnsignedInt)strtoul(tok[0] == '#' ? tok + 1 : tok, nullptr, 16));
		else
			keys->push_back((UnsignedInt)Sage::instanceHash(tok));
	}
}

//-------------------------------------------------------------------------------------------------
void CC3LargeGroupAudioUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "FramesBetweenUpdatesMin", INI::parseInt, nullptr, offsetof(CC3LargeGroupAudioUpdateModuleData, m_framesBetweenUpdatesMin) },
		{ "FramesBetweenUpdatesVariation", INI::parseInt, nullptr, offsetof(CC3LargeGroupAudioUpdateModuleData, m_framesBetweenUpdatesVariation) },
		{ "UnitWeight", INI::parseInt, nullptr, offsetof(CC3LargeGroupAudioUpdateModuleData, m_unitWeight) },
		{ "Key", CC3LargeGroupAudioUpdateModuleData::parseKeyAppend, nullptr, offsetof(CC3LargeGroupAudioUpdateModuleData, m_largeGroupKeys) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3LargeGroupAudioUpdate::CC3LargeGroupAudioUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
CC3LargeGroupAudioUpdate::~CC3LargeGroupAudioUpdate()
{
	notifyClientGroupAudio(FALSE);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5C737C: (FramesBetweenUpdatesMin + 1 + rand(0, FramesBetweenUpdatesVariation)), scaled from 15 Hz to engine frames.
UpdateSleepTime CC3LargeGroupAudioUpdate::nextSleepTime() const
{
	const CC3LargeGroupAudioUpdateModuleData *d = getCC3LargeGroupAudioUpdateModuleData();
	const Int var = d->m_framesBetweenUpdatesVariation > 0 ? d->m_framesBetweenUpdatesVariation : 0;
	const Int base15 = (d->m_framesBetweenUpdatesMin > 0 ? d->m_framesBetweenUpdatesMin : 0) + 1 + GameLogicRandomValue(0, var);
	const Int engineFrames = base15 * (LOGICFRAMES_PER_SECOND / 15);
	return UPDATE_SLEEP(engineFrames > 0 ? (UnsignedInt)engineFrames : 1u);
}

//-------------------------------------------------------------------------------------------------
void CC3LargeGroupAudioUpdate::notifyClientGroupAudio(Bool active)
{
	if (active)
	{
		Object *obj = getObject();
		Drawable *draw = obj != nullptr ? obj->getDrawable() : nullptr;
		const CC3LargeGroupAudioUpdateModuleData *d = getCC3LargeGroupAudioUpdateModuleData();
		if (draw != nullptr && TheRA3LargeGroupAudioUpdate != nullptr && !d->m_largeGroupKeys.empty())
		{
			const Bool audible = !obj->isEffectivelyDead() && !draw->isDrawableEffectivelyHidden();
			TheRA3LargeGroupAudioUpdate(draw, d->m_largeGroupKeys.data(), d->m_largeGroupKeys.size(),
				(UnsignedShort)(d->m_unitWeight > 0 ? d->m_unitWeight : 1), audible);
			m_registered = audible;
		}
	}
	else if (m_registered)
	{
		Object *obj = getObject();
		Drawable *draw = obj != nullptr ? obj->getDrawable() : nullptr;
		const CC3LargeGroupAudioUpdateModuleData *d = getCC3LargeGroupAudioUpdateModuleData();
		if (draw != nullptr && TheRA3LargeGroupAudioUpdate != nullptr && !d->m_largeGroupKeys.empty())
		{
			TheRA3LargeGroupAudioUpdate(draw, d->m_largeGroupKeys.data(), d->m_largeGroupKeys.size(),
				(UnsignedShort)(d->m_unitWeight > 0 ? d->m_unitWeight : 1), FALSE);
		}
		m_registered = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x643673: register and arm randomized update sleep on object creation.
void CC3LargeGroupAudioUpdate::onObjectCreated()
{
	Object *obj = getObject();
	if (obj != nullptr)
	{
		notifyClientGroupAudio(TRUE);
		setWakeFrame(obj, nextSleepTime());
	}
}

//-------------------------------------------------------------------------------------------------
void CC3LargeGroupAudioUpdate::onDelete()
{
	notifyClientGroupAudio(FALSE);
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x6208CB: refresh group audio state and schedule next randomized wake.
UpdateSleepTime CC3LargeGroupAudioUpdate::update()
{
	notifyClientGroupAudio(TRUE);
	return nextSleepTime();
}

//-------------------------------------------------------------------------------------------------
void CC3LargeGroupAudioUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void CC3LargeGroupAudioUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void CC3LargeGroupAudioUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
