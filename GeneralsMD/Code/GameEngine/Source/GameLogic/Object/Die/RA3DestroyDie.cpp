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

// RA3DestroyDie.cpp -- 1:1 module for DestroyDie.xsd

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3DestroyDie.h"

//-------------------------------------------------------------------------------------------------
RA3DestroyDie::RA3DestroyDie(Thing *thing, const ModuleData *moduleData)
	: RA3DieModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3DestroyDie::~RA3DestroyDie()
{
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyDie::onDie(const DamageInfo *damageInfo)
{
	Object *obj = getObject();
	if (!isDieApplicable(damageInfo))
		return;
	TheGameLogic->destroyObject(obj);
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyDie::crc(Xfer *xfer)
{
	RA3DieModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyDie::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3DieModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyDie::loadPostProcess()
{
	RA3DieModule::loadPostProcess();
}
