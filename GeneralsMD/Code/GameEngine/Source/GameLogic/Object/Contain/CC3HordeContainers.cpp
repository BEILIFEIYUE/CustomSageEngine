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

// CC3HordeContainers.cpp -- Command & Conquer 3's containers that take squads (CC3HordeTransportContain.h,
// CC3HordeGarrisonContain.h, CC3TunnelContain.h)

#include "PreRTS.h"

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/CC3HordeGarrisonContain.h"
#include "GameLogic/Module/CC3HordeTransportContain.h"
#include "GameLogic/Module/CC3TunnelContain.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
CC3HordeTransportContain::CC3HordeTransportContain( Thing *thing, const ModuleData *moduleData ) : RA3HordeTransportContain( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeTransportContain::~CC3HordeTransportContain()
{
}

//-------------------------------------------------------------------------------------------------
/** (5D323E: Zero Hour's, with the locomotor the rider has) */
//-------------------------------------------------------------------------------------------------
Bool CC3HordeTransportContain::isSpecificRiderFreeToExit( Object *obj )
{
	if (!RA3HordeContain::enterOn())
		return RA3HordeTransportContain::isSpecificRiderFreeToExit( obj );
	if (obj == nullptr)
		return TRUE;
	const Object *me = getObject();
	const AIUpdateInterface *ai = me->getAI();
	if (ai != nullptr && ai->getAiFreeToExit( obj ) != FREE_TO_EXIT)
		return FALSE;
	if (me->isUsingAirborneLocomotor())
		return TRUE;
	const AIUpdateInterface *his = obj->getAI();
	return his != nullptr && his->hasCurLocomotor() &&
		TheAI->pathfinder()->validMovementTerrain( me->getLayer(), his->getCurLocomotorLegalSurfaces(), me->getPosition() );
}

//-------------------------------------------------------------------------------------------------
CC3HordeGarrisonContain::CC3HordeGarrisonContain( Thing *thing, const ModuleData *moduleData ) : RA3HordeGarrisonContain( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeGarrisonContain::~CC3HordeGarrisonContain()
{
}

//-------------------------------------------------------------------------------------------------
CC3TunnelContain::CC3TunnelContain( Thing *thing, const ModuleData *moduleData ) : RA3TunnelContain( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3TunnelContain::~CC3TunnelContain()
{
}
