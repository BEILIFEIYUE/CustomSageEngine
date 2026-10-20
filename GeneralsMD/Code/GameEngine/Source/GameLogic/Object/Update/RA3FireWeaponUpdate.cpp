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

// RA3FireWeaponUpdate.cpp -- see RA3FireWeaponUpdate.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/RA3FireWeaponUpdate.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon",       INI::parseAsciiString,         nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_weaponName ) },
		{ "InitialDelay", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_initialDelay ) },
		{ "Interval",     INI::parseDurationUnsignedInt, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_interval ) },
		{ "OneShot",      INI::parseBool,                nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_oneShot ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponUpdate::RA3FireWeaponUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const UnsignedInt delay = getRA3FireWeaponUpdateModuleData()->m_initialDelay;
	setWakeFrame(getObject(), delay > 0 ? UPDATE_SLEEP(delay) : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponUpdate::~RA3FireWeaponUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3FireWeaponUpdate::update()
{
	const RA3FireWeaponUpdateModuleData *d = getRA3FireWeaponUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (const WeaponTemplate *wt = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr)
		TheWeaponStore->createAndFireTempWeapon(wt, obj, obj->getPosition());
	if (d->m_oneShot)
		return UPDATE_SLEEP_FOREVER;
	return UPDATE_SLEEP(d->m_interval > 0 ? d->m_interval : 1);
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
