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

// CC3AIUpdateInterface.h -- Command & Conquer 3: the units' AI module (AIUpdate).
// Its parameters are Red Alert 3's of the same names (RA3AIUpdateInterface); what is the game's own goes here.

#pragma once

#include "GameLogic/Module/RA3AIUpdateInterface.h"

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class CC3AIUpdateInterface : public RA3AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3AIUpdateInterface, "CC3AIUpdateInterface" )
	MAKE_CC3_MODULE_MACRO( CC3AIUpdateInterface )

public:
	CC3AIUpdateInterface( Thing *thing, const ModuleData *moduleData );

	/// (61CBC5) once idle, into what its power has called (CC3CreateAndEnterObjectSpecialPower)
	virtual UpdateSleepTime update() override;

protected:
	virtual AIStateMachine *makeStateMachine() override;

private:
	Bool m_calls = FALSE;	///< it has a power that makes what it gets into
};
