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

// RA3SpiderHoleUpdate.cpp -- the tank buster's hole (RA3SpiderHoleUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Xfer.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Module/RA3SpiderHoleUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3SpiderHoleUpdate::RA3SpiderHoleUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3SpiderHoleUpdate::~RA3SpiderHoleUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** Its armor set as it goes into the hole and out of it */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpiderHoleUpdate::update()
{
	Object *obj = getObject();
	const Bool inHole = !obj->isEffectivelyDead() && RA3WeaponStatuses::isOn(obj, "IN_SPIDER_HOLE");
	if (inHole != m_inHole)
	{
		m_inHole = inHole;
		if (inHole)
			obj->setArmorSetFlag(ARMORSET_IN_SPIDER_HOLE);
		else
			obj->clearArmorSetFlag(ARMORSET_IN_SPIDER_HOLE);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpiderHoleUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_inHole );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether it is in the hole */
//-------------------------------------------------------------------------------------------------
void RA3SpiderHoleUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_inHole );
}

//-------------------------------------------------------------------------------------------------
void RA3SpiderHoleUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
