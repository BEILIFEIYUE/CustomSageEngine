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

// FILE: RA3ImmortalBody.cpp //////////////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising ImmortalBody module (ImmortalBody.xsd).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3ImmortalBody.h"

//-------------------------------------------------------------------------------------------------
RA3ImmortalBody::RA3ImmortalBody(Thing *thing, const ModuleData *moduleData) :
	RA3ActiveBody(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3ImmortalBody::~RA3ImmortalBody()
{
}

//-------------------------------------------------------------------------------------------------
/** (765860, E1) no change leaves it with less than 1 */
void RA3ImmortalBody::internalChangeHealth(Real delta)
{
	const Real most = 1.0f - RA3ActiveBody::getHealth();
	RA3ActiveBody::internalChangeHealth(delta > most ? delta : most);
	DEBUG_ASSERTCRASH((getHealth() > 0.0f && !getObject()->isEffectivelyDead()), ("RA3ImmortalBody objects should never get marked as dead!"));
}

//-------------------------------------------------------------------------------------------------
void RA3ImmortalBody::crc(Xfer *xfer)
{
	RA3ActiveBody::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ImmortalBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3ActiveBody::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ImmortalBody::loadPostProcess()
{
	RA3ActiveBody::loadPostProcess();
}
