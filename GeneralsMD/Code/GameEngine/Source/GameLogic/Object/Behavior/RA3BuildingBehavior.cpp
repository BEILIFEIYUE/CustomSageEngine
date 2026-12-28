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

// ---------------------------------------------------------------------------
// RA3BuildingBehavior.cpp -- 1:1 module for Building.xsd
// (XML type BuildingBehavior, retail ctor 0x006E1610, hash 0x815A9161).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3BuildingBehavior.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Pathfinder.h"

//-------------------------------------------------------------------------------------------------
void RA3BuildingBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "NightWindowObject",     INI::parseAsciiString, nullptr, offsetof(RA3BuildingBehaviorModuleData, m_nightWindowObject) },
		{ "FireWindowObject",      INI::parseAsciiString, nullptr, offsetof(RA3BuildingBehaviorModuleData, m_fireWindowObject) },
		{ "GlowWindowObject",      INI::parseAsciiString, nullptr, offsetof(RA3BuildingBehaviorModuleData, m_glowWindowObject) },
		{ "NightFireWindowObject", INI::parseAsciiString, nullptr, offsetof(RA3BuildingBehaviorModuleData, m_nightFireWindowObject) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_NIGHT_WINDOWS_OLD=1: a building's windows are left as its model has them, as before
static Bool windowsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NIGHT_WINDOWS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool RA3BuildingBehavior::isNight() { return TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT; }

void RA3BuildingBehavior::showPart( Object *building, const AsciiString &part, Bool shown )
{
	if (part.isNotEmpty() && building->getDrawable() != nullptr)
		building->getDrawable()->showSubObject( part, shown );
}

//-------------------------------------------------------------------------------------------------
RA3BuildingBehavior::RA3BuildingBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), windowsOn() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3BuildingBehavior::~RA3BuildingBehavior()
{
}

//-------------------------------------------------------------------------------------------------
/// (6D4200) those are looked after for as long as the building stands
Bool RA3BuildingBehavior::burnsInside() const
{
	const RA3BuildingBehaviorModuleData *d = getRA3BuildingBehaviorModuleData();
	return d->m_fireWindowObject.isNotEmpty() || d->m_glowWindowObject.isNotEmpty() || d->m_nightFireWindowObject.isNotEmpty();
}

/// (6D4120)
void RA3BuildingBehavior::showAll( Bool lit )
{
	const RA3BuildingBehaviorModuleData *d = getRA3BuildingBehaviorModuleData();
	for (const AsciiString *part : { &d->m_nightWindowObject, &d->m_fireWindowObject, &d->m_glowWindowObject, &d->m_nightFireWindowObject })
		showPart( getObject(), *part, lit );
}

/// (6E1760) its lights go out within two seconds: each frame it is even whether they change; the draw is one of the logic's
void RA3BuildingBehavior::flicker()
{
	if (--m_flickers == 0)
		m_lit = FALSE;
	else if (GameLogicRandomValueReal( 0.0f, 1.0f ) < 0.5f)
		m_lit = !m_lit;
	else
		return;
	showAll( m_lit );
}

/// (6E1700)
void RA3BuildingBehavior::setLightsOut( Object *building, Bool out )
{
	if (!windowsOn() || !isNight() || building == nullptr)
		return;
	static const NameKeyType key = NAMEKEY( "RA3BuildingBehavior" );
	RA3BuildingBehavior *windows = static_cast<RA3BuildingBehavior *>( building->findUpdateModule( key ) );
	if (windows == nullptr || windows->m_out == out)
		return;
	windows->m_out = out;
	windows->m_flickers = out ? 2 * LOGICFRAMES_PER_SECOND : 0;
	if (!out)
		windows->m_fresh = TRUE;
	windows->setWakeFrame( building, UPDATE_SLEEP_NONE );
}

/** (6E17F0, E1) nothing while it is not built yet. Then its windows are lit at night and dark by day; a building with windows for a fire goes on: they show
	* while it is AFLAME, the one for a fire at night only then */
UpdateSleepTime RA3BuildingBehavior::update()
{
	Object *building = getObject();
	if (!windowsOn() || building->getDrawable() == nullptr ||
		(building->isEffectivelyDead() && !RA3WeaponStatuses::isOn( building, "PHANTOM_STRUCTURE" )))
		return UPDATE_SLEEP_FOREVER;
	const ModelConditionFlags &looks = building->getDrawable()->getModelConditionFlags();
	if (looks.test( MODELCONDITION_AWAITING_CONSTRUCTION ) || looks.test( MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED ))
		return UPDATE_SLEEP_NONE;
	if (m_fresh)
	{
		m_fresh = FALSE;
		showAll( isNight() && !m_out );
		return burnsInside() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
	}
	if (m_flickers > 0)
	{
		flicker();
		return m_flickers > 0 || burnsInside() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
	}
	const Bool aflame = RA3WeaponStatuses::isOn( building, "AFLAME" );
	if (aflame != m_aflame)
	{
		const RA3BuildingBehaviorModuleData *d = getRA3BuildingBehaviorModuleData();
		m_aflame = aflame;
		showPart( building, d->m_nightWindowObject, isNight() );
		showPart( building, d->m_fireWindowObject, aflame );
		showPart( building, d->m_glowWindowObject, aflame );
		showPart( building, d->m_nightFireWindowObject, aflame && isNight() );
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3BuildingBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3BuildingBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;		// 2: its lights
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if (version >= 2)
	{
		xfer->xferUnsignedInt( &m_flickers );
		xfer->xferBool( &m_aflame );
		xfer->xferBool( &m_fresh );
		xfer->xferBool( &m_out );
		xfer->xferBool( &m_lit );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3BuildingBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
