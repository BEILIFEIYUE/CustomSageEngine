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
// CC3TunnelTeleportContain.cpp -- Command & Conquer 3 1.9 TunnelTeleportContain
// (0x66EB1F, 0x5FC49E, 0x62F743 horde + member teleportation).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/CC3TunnelTeleportContain.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"

//-------------------------------------------------------------------------------------------------
CC3TunnelTeleportContain::CC3TunnelTeleportContain(Thing *thing, const ModuleData *moduleData)
	: RA3TunnelTeleportContain(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3TunnelTeleportContain::~CC3TunnelTeleportContain()
{
}

//-------------------------------------------------------------------------------------------------
/// 0x62F743 (CC3 E2): for a squad, teleport both the squad nexus and all living uncontained members
/// to the partner wormhole and issue move-out exit order.
void CC3TunnelTeleportContain::teleportRiderToPartner(Object *rider, Object *partner, const Coord3D &partnerEntry,
                                                      const Coord3D &partnerExit, CommandSourceType cmdSource)
{
	if (RA3HordeContain *horde = RA3HordeContain::of(rider))
	{
		rider->setPosition(&partnerEntry);
		rider->setOrientation(partner->getOrientation());
		horde->membersTeleport(partnerEntry, partner->getOrientation());
		if (AIUpdateInterface *ai = rider->getAI())
		{
			ai->ignoreObstacle(partner);
			ai->setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND);
			Coord3D exitDest = partnerExit;
			if (RA3Pathfinder::get() != nullptr)
				RA3Pathfinder::get()->adjustExitPoint(rider, ai->getPathfindLocoProps(), &exitDest);
			RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_SQUAD, &exitDest, cmdSource);
		}
		return;
	}
	RA3TunnelTeleportContain::teleportRiderToPartner(rider, partner, partnerEntry, partnerExit, cmdSource);
}
