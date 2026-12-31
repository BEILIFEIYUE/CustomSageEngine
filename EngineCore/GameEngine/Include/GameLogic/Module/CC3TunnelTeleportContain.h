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
// CC3TunnelTeleportContain.h -- Command & Conquer 3 1.9 TunnelTeleportContain
// (0x66EB1F, 0x5FC49E, 0x62F743), derived from RA3TunnelTeleportContain with
// squad-wide teleportation.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3TunnelTeleportContain.h"

//-------------------------------------------------------------------------------------------------
class CC3TunnelTeleportContain : public RA3TunnelTeleportContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3TunnelTeleportContain, "CC3TunnelTeleportContain")
	MAKE_CC3_MODULE_MACRO(CC3TunnelTeleportContain)

public:
	CC3TunnelTeleportContain(Thing *thing, const ModuleData *moduleData);

protected:
	virtual void teleportRiderToPartner(Object *rider, Object *partner, const Coord3D &partnerEntry,
	                                    const Coord3D &partnerExit, CommandSourceType cmdSource) override;
};
