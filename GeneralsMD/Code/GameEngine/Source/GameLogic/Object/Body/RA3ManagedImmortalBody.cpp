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

// FILE: RA3ManagedImmortalBody.cpp ///////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising ManagedImmortalBody module (ManagedImmortalBody.xsd).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3ManagedImmortalBody.h"

//-------------------------------------------------------------------------------------------------
RA3ManagedImmortalBody::RA3ManagedImmortalBody(Thing *thing, const ModuleData *moduleData) :
	RA3ManagedActiveBody(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3ManagedImmortalBody::~RA3ManagedImmortalBody()
{
}

//-------------------------------------------------------------------------------------------------
/** (765860, E1: ImmortalBody's, in its table C475C0 too) no change leaves it with less than 1 */
void RA3ManagedImmortalBody::internalChangeHealth(Real delta)
{
	const Real most = 1.0f - RA3ActiveBody::getHealth();
	RA3ManagedActiveBody::internalChangeHealth(delta > most ? delta : most);
	DEBUG_ASSERTCRASH((getHealth() > 0.0f && !getObject()->isEffectivelyDead()), ("RA3ManagedImmortalBody objects should never get marked as dead!"));
}

//-------------------------------------------------------------------------------------------------
void RA3ManagedImmortalBody::crc(Xfer *xfer)
{
	RA3ManagedActiveBody::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ManagedImmortalBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3ManagedActiveBody::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ManagedImmortalBody::loadPostProcess()
{
	RA3ManagedActiveBody::loadPostProcess();
}
