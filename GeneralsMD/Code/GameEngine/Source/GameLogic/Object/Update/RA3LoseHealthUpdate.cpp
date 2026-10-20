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


// RA3LoseHealthUpdate.cpp -- health lost while a status is on (RA3LoseHealthUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_DEATH_NAMES

#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3LoseHealthUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

namespace
{
const UnsignedInt STEP_FRAMES = 5;
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3LoseHealthUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DamagePerSecond", INI::parseReal, nullptr, offsetof(RA3LoseHealthUpdateModuleData, m_damagePerSecond) },
		{ "DeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3LoseHealthUpdateModuleData, m_deathType) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LoseHealthUpdateModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LoseHealthUpdateModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LoseHealthUpdate::RA3LoseHealthUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP(STEP_FRAMES));
}

//-------------------------------------------------------------------------------------------------
RA3LoseHealthUpdate::~RA3LoseHealthUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LoseHealthUpdate::update()
{
	const RA3LoseHealthUpdateModuleData *d = getRA3LoseHealthUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return UPDATE_SLEEP(STEP_FRAMES);
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return UPDATE_SLEEP(STEP_FRAMES);
	DamageInfo damage;
	damage.in.m_damageType = DAMAGE_UNRESISTABLE;
	damage.in.m_deathType = d->m_deathType;
	damage.in.m_sourceID = obj->getID();
	damage.in.m_amount = d->m_damagePerSecond * (Real)STEP_FRAMES / (Real)LOGICFRAMES_PER_SECOND;
	obj->attemptDamage(&damage);
	return UPDATE_SLEEP(STEP_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void RA3LoseHealthUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3LoseHealthUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LoseHealthUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
