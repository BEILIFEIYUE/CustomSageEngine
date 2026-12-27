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
// CC3TransportPowers.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.16): a called transport leaving (the powers:
// CC3CreateAndEnterObjectSpecialPower.h, CC3MoveToPositionAndEvacuateSpecialPower.h).
//
// CC3FlyOffAfterUnloadUpdate (a TransportHelicopterAIUpdate's FlyOffMapOnUnload: the Ox called for): once it has carried
// someone and is empty again, it flies to the nearest edge of the map and is gone.
//
//   Behavior = CC3FlyOffAfterUnloadUpdate ModuleTag_CC3FlyOff
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/Geometry.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class CC3FlyOffAfterUnloadUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3FlyOffAfterUnloadUpdate, "CC3FlyOffAfterUnloadUpdate" )
	MAKE_STANDARD_MODULE_MACRO( CC3FlyOffAfterUnloadUpdate )

public:
	CC3FlyOffAfterUnloadUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;

private:
	Bool m_carried;      ///< it has had someone inside
	Bool m_leaving;      ///< on its way off the map
	Coord3D m_edge;      ///< where it leaves
};
