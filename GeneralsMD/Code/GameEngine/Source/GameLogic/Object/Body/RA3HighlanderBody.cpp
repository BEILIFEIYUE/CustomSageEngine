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

// FILE: RA3HighlanderBody.cpp ////////////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising HighlanderBody module (HighlanderBody.xsd).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3HighlanderBody.h"

//-------------------------------------------------------------------------------------------------
RA3HighlanderBody::RA3HighlanderBody(Thing *thing, const ModuleData *moduleData) :
	RA3ActiveBody(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3HighlanderBody::~RA3HighlanderBody()
{
}

//-------------------------------------------------------------------------------------------------
/** (7D3110, E1) only UNRESISTABLE takes its last 1: any other hit is cut down before its armor */
void RA3HighlanderBody::attemptDamage(DamageInfo *damageInfo)
{
	if (damageInfo && damageInfo->in.m_damageType != DAMAGE_UNRESISTABLE)
	{
		const Real spare = getHealth() - 1.0f;
		if (spare <= damageInfo->in.m_amount)
			damageInfo->in.m_amount = spare;
	}
	RA3ActiveBody::attemptDamage(damageInfo);
}

//-------------------------------------------------------------------------------------------------
void RA3HighlanderBody::crc(Xfer *xfer)
{
	RA3ActiveBody::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3HighlanderBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3ActiveBody::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3HighlanderBody::loadPostProcess()
{
	RA3ActiveBody::loadPostProcess();
}
