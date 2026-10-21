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

// RA3Drones.cpp -- drones, the objects that live on what made them (RA3Drones.h, R6.6)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3Drones.h"
#include "GameLogic/Object.h"

namespace
{
// how often it looks at its producer
const UnsignedInt CHECK_FRAMES = 3;
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeathModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DieOnProducerDisabled", INI::parseBool, nullptr, offsetof(RA3DieOnProducerDeathModuleData, m_dieOnProducerDisabled) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DieOnProducerDeath::RA3DieOnProducerDeath( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP(CHECK_FRAMES));
}

//-------------------------------------------------------------------------------------------------
RA3DieOnProducerDeath::~RA3DieOnProducerDeath()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DieOnProducerDeath::update()
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// (nothing made it: it lives on)
	const ObjectID producerID = obj->getProducerID();
	if (producerID == INVALID_ID)
		return UPDATE_SLEEP_FOREVER;
	const Object *producer = TheGameLogic->findObjectByID(producerID);
	if (producer == nullptr || producer->isEffectivelyDead() ||
	    (getRA3DieOnProducerDeathModuleData()->m_dieOnProducerDisabled && producer->isDisabled()))
	{
		obj->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(CHECK_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeath::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeath::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeath::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
