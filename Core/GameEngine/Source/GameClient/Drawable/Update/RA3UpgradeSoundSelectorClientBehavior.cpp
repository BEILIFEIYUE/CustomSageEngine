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

#include "GameClient/Module/RA3UpgradeSoundSelectorClientBehavior.h"
#include "Common/Xfer.h"

void RA3UpgradeSoundSelectorClientBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SoundSelectorClientUpdateModuleData::buildFieldParse(p);
}

RA3UpgradeSoundSelectorClientBehavior::RA3UpgradeSoundSelectorClientBehavior(Thing *thing, const ModuleData *moduleData)
	: RA3SoundSelectorClientUpdate(thing, moduleData)
{
}

RA3UpgradeSoundSelectorClientBehavior::~RA3UpgradeSoundSelectorClientBehavior()
{
}

void RA3UpgradeSoundSelectorClientBehavior::crc(Xfer *xfer)
{
	RA3SoundSelectorClientUpdate::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// (877130, E1) its version, and its base's
void RA3UpgradeSoundSelectorClientBehavior::xfer(Xfer *xfer)
{
	XferVersion one = 1;
	xfer->xferVersion(&one, one);
	RA3SoundSelectorClientUpdate::xfer(xfer);
}

void RA3UpgradeSoundSelectorClientBehavior::loadPostProcess()
{
	RA3SoundSelectorClientUpdate::loadPostProcess();
}
