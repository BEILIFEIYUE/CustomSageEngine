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
// RA3TunnelTeleportContain.h -- Red Alert 3 1.12 TunnelTeleportContain
// (0x7E0180 create, 0x734850 findPartner, 0x751C30 addToContain, 0x7C6620 xfer;
// CC3 1.9 0x66EB1F create, 0x5FC49E findPartner, 0x62F743 addToContain, 0x65F6CB xfer).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3HordeContainers.h"

class Object;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3TunnelTeleportContainModuleData : public RA3TunnelContainModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3TunnelTeleportContain : public RA3TunnelContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TunnelTeleportContain, "RA3TunnelTeleportContain")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3TunnelTeleportContain, RA3TunnelTeleportContainModuleData)

public:
	RA3TunnelTeleportContain(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Bool tunnelTeleportOn();
	static RA3TunnelTeleportContain *of(const Object *obj);

	/// 0x5FC49E (CC3 E2) / 0x734850 (RA3 E2): find alive partner tunnel created on the same frame.
	Object *findPartner() const;

	virtual void addToContain(Object *obj) override;

protected:
	virtual void teleportRiderToPartner(Object *rider, Object *partner, const Coord3D &partnerEntry,
	                                    const Coord3D &partnerExit, CommandSourceType cmdSource);
};
