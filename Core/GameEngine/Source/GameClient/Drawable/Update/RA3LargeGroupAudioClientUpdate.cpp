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

#include "GameClient/Module/RA3LargeGroupAudioClientUpdate.h"
#include "Common/GameAudio.h"
#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"

namespace
{
void parseLargeGroupKey(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3LargeGroupAudioClientUpdateModuleData *self = (RA3LargeGroupAudioClientUpdateModuleData *)instance;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		const UnsignedInt key = (UnsignedInt)strtoul(token, nullptr, 10);
		if (key != 0)
			self->m_largeGroupKeys.push_back(key);
	}
}

void parseLargeGroupWeight(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3LargeGroupAudioClientUpdateModuleData *self = (RA3LargeGroupAudioClientUpdateModuleData *)instance;
	if (const char *token = ini->getNextTokenOrNull())
	{
		const int w = atoi(token);
		self->m_largeGroupWeight = (UnsignedShort)(w > 0 ? w : 1);
	}
}
}

//-------------------------------------------------------------------------------------------------
void (*TheRA3LargeGroupAudioUpdate)(const Drawable *draw, const UnsignedInt *keys, size_t keyCount, UnsignedShort unitWeight, Bool active) = nullptr;

//-------------------------------------------------------------------------------------------------
void RA3LargeGroupAudioClientUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ClientUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] = {
		{"LargeGroupKey", parseLargeGroupKey, nullptr, 0},
		{"LargeGroupWeight", parseLargeGroupWeight, nullptr, 0},
		{nullptr, nullptr, nullptr, 0}};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LargeGroupAudioClientUpdate::RA3LargeGroupAudioClientUpdate(Thing *thing, const ModuleData *moduleData)
	: ClientUpdateModule(thing, moduleData), m_registeredLargeGroup(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3LargeGroupAudioClientUpdate::~RA3LargeGroupAudioClientUpdate()
{
	stop();
}

//-------------------------------------------------------------------------------------------------
void RA3LargeGroupAudioClientUpdate::stop()
{
	if (m_registeredLargeGroup)
	{
		if (TheRA3LargeGroupAudioUpdate)
			TheRA3LargeGroupAudioUpdate(getDrawable(), nullptr, 0, 0, FALSE);
		m_registeredLargeGroup = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LargeGroupAudioClientUpdate::clientUpdate()
{
	const Drawable *draw = getDrawable();
	if (!draw || !TheAudio)
		return;
	const RA3LargeGroupAudioClientUpdateModuleData *d = getRA3LargeGroupAudioClientUpdateModuleData();
	if (!d->m_largeGroupKeys.empty() && TheRA3LargeGroupAudioUpdate)
	{
		TheRA3LargeGroupAudioUpdate(draw, d->m_largeGroupKeys.data(), d->m_largeGroupKeys.size(), d->m_largeGroupWeight, TRUE);
		m_registeredLargeGroup = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LargeGroupAudioClientUpdate::crc(Xfer *xfer)
{
	ClientUpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3LargeGroupAudioClientUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	ClientUpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3LargeGroupAudioClientUpdate::loadPostProcess()
{
	ClientUpdateModule::loadPostProcess();
	m_registeredLargeGroup = FALSE;
}
