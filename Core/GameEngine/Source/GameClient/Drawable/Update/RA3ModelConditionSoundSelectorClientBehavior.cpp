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

#include "GameClient/Module/RA3ModelConditionSoundSelectorClientBehavior.h"
#include "Common/Xfer.h"

void RA3ModelConditionSoundSelectorClientBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SoundSelectorClientUpdateModuleData::buildFieldParse(p);
}

RA3ModelConditionSoundSelectorClientBehavior::RA3ModelConditionSoundSelectorClientBehavior(Thing *thing, const ModuleData *moduleData)
	: RA3SoundSelectorClientUpdate(thing, moduleData)
{
}

RA3ModelConditionSoundSelectorClientBehavior::~RA3ModelConditionSoundSelectorClientBehavior()
{
}

void RA3ModelConditionSoundSelectorClientBehavior::crc(Xfer *xfer)
{
	RA3SoundSelectorClientUpdate::crc(xfer);
}

void RA3ModelConditionSoundSelectorClientBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3SoundSelectorClientUpdate::xfer(xfer);
}

void RA3ModelConditionSoundSelectorClientBehavior::loadPostProcess()
{
	RA3SoundSelectorClientUpdate::loadPostProcess();
}
