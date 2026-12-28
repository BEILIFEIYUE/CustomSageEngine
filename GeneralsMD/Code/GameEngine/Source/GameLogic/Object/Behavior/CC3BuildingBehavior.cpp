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
// CC3BuildingBehavior.cpp -- Command & Conquer 3 1.9 BuildingBehavior::update
// (0x5CE9AA, E1 + E2): on first built frame, shows NightWindowObject only at
// night, hides FireWindowObject / GlowWindowObject / NightFireWindowObject,
// sleeps forever if none of the three fire window subobjects exist, otherwise
// falls through on the same tick to check AFLAME status.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/CC3BuildingBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

static Bool cc3BuildingBehaviorOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_BUILDING_BEHAVIOR_OLD");
	return Sage::cc3Sage2() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
CC3BuildingBehavior::CC3BuildingBehavior( Thing *thing, const ModuleData *moduleData )
	: RA3BuildingBehavior( thing, moduleData )
{
	setWakeFrame( getObject(), cc3BuildingBehaviorOn() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
CC3BuildingBehavior::~CC3BuildingBehavior()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3BuildingBehavior::update()
{
	Object *building = getObject();
	if (!cc3BuildingBehaviorOn() || building->getDrawable() == nullptr ||
	    (building->isEffectivelyDead() && !RA3WeaponStatuses::isOn( building, "PHANTOM_STRUCTURE" )))
		return UPDATE_SLEEP_FOREVER;

	const ModelConditionFlags &looks = building->getDrawable()->getModelConditionFlags();
	if (looks.test( MODELCONDITION_AWAITING_CONSTRUCTION ) || looks.test( MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED ))
		return UPDATE_SLEEP_NONE;

	const RA3BuildingBehaviorModuleData *d = static_cast<const RA3BuildingBehaviorModuleData *>( getModuleData() );
	if (m_fresh)
	{
		m_fresh = FALSE;
		showPart( building, d->m_nightWindowObject, isNight() );
		showPart( building, d->m_fireWindowObject, FALSE );
		showPart( building, d->m_glowWindowObject, FALSE );
		showPart( building, d->m_nightFireWindowObject, FALSE );
		if (!burnsInside())
			return UPDATE_SLEEP_FOREVER;
	}

	const Bool aflame = RA3WeaponStatuses::isOn( building, "AFLAME" );
	if (aflame != m_aflame)
	{
		m_aflame = aflame;
		showPart( building, d->m_nightWindowObject, isNight() );
		showPart( building, d->m_fireWindowObject, aflame );
		showPart( building, d->m_glowWindowObject, aflame );
		showPart( building, d->m_nightFireWindowObject, aflame && isNight() );
	}
	return UPDATE_SLEEP_NONE;
}
