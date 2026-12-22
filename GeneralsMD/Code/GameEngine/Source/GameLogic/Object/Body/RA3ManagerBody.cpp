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

// FILE: RA3ManagerBody.cpp ///////////////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising ManagerBody module (ManagerBody.xsd, bridge shell 0x72F980 / 0x72FBC0).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3ManagerBody.h"

//-------------------------------------------------------------------------------------------------
RA3ManagerBody::RA3ManagerBody(Thing *thing, const ModuleData *moduleData) :
	RA3ImmortalBody(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3ManagerBody::~RA3ManagerBody()
{
}

//-------------------------------------------------------------------------------------------------
Real RA3ManagerBody::getHealth() const
{
	Real h;
	if (getObject()->isKindOf(KINDOF_BRIDGE) && RA3BridgeBuilderBehavior::shellHealth(getObject(), &h, nullptr))
		return h;
	return RA3ActiveBody::getHealth();
}

//-------------------------------------------------------------------------------------------------
Real RA3ManagerBody::getMaxHealth() const
{
	Real m;
	if (getObject()->isKindOf(KINDOF_BRIDGE) && RA3BridgeBuilderBehavior::shellHealth(getObject(), nullptr, &m))
		return m;
	return RA3ActiveBody::getMaxHealth();
}

//-------------------------------------------------------------------------------------------------
void RA3ManagerBody::crc(Xfer *xfer)
{
	RA3ImmortalBody::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ManagerBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3ImmortalBody::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ManagerBody::loadPostProcess()
{
	RA3ImmortalBody::loadPostProcess();
}
