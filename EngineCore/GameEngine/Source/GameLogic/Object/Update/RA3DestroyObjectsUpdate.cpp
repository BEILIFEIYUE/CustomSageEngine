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

#include "PreRTS.h"

#include "GameLogic/Module/RA3DestroyObjectsUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include <cmath>
#include <cstdio>	// CustomSageEngine (rules 4, E203 12-07, 8c BOMBARD_DRAW) its [drawenter] log
#include <set>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// CustomSageEngine (rules 4, E146 12-04) the curve's switch
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ShapeTest.h"	// CustomSageEngine (rules 4, E212 12-08, 9-5) the chooser's SPHERE
#include "Common/StateMachine.h"	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL) the victim's machine reset when it is let go
#include "Common/ThingFactory.h"	// (E224) the arm objects
#include "GameLogic/Locomotor.h"	// (E224) the pull's speed factor
#include <algorithm>	// (E224) the waiting list's sort
#include "Common/Player.h"	// CustomSageEngine (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the player's store
#include "Common/GameState.h"	// CustomSageEngine (rules 4, E257 12-14, STORE_CONSUME) no store taken while a save is loaded
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

} // namespace

// ================================================================================================
// RA3DestroyObjectsUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3DestroyObjectsUpdateModuleData, m_radius) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3DestroyObjectsUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DestroyObjectsUpdate::RA3DestroyObjectsUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	// (6F1420, E1) no time set: in the frame it is made in. CSE_RA3_FIRST_UPDATE_OLD=1: the next
	if (!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_FIRST_UPDATE_OLD")))
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3DestroyObjectsUpdate::~RA3DestroyObjectsUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DestroyObjectsUpdate::update()
{
	const RA3DestroyObjectsUpdateModuleData *d = getRA3DestroyObjectsUpdateModuleData();
	Object *obj = getObject();
	// (73C4D0, 723020, 994690 E2) once: all within the radius, centre to centre on the ground, that the filter takes, itself not left out.
	// CSE_RA3_DESTROYOBJ_CENTER_OLD=1: from the bounding spheres and never itself, as before
	const char *old = CSE_LOGIC_ENV("CSE_RA3_DESTROYOBJ_CENTER_OLD");
	const Bool centres = RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius,
		centres ? FROM_CENTER_2D : FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *found = iter->first(); found != nullptr; found = iter->next())
	{
		if (found->isDestroyed() || (found == obj && !centres) || (centres && found->isEffectivelyDead()))	// (6DE800 E1: the living alone)
			continue;
		if (d->m_filter.matches(found, obj))
			TheGameLogic->destroyObject(found);
	}
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DestroyObjectsUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

