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
// CC3HordeAIUpdate.h -- Command & Conquer 3 / Kane's Wrath SAGE 2.0 derived
// squad AI module over RA3HordeAIUpdate (HordeAIUpdate.xsd), preserving CC3
// 1.9 state 56 (0x59155D) + delayed airlift entry (0x61CBC5).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3HordeAIUpdate.h"

//-------------------------------------------------------------------------------------------------
class CC3HordeAIUpdate : public RA3HordeAIUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeAIUpdate, "CC3HordeAIUpdate" )
	MAKE_CC3_MODULE_MACRO( CC3HordeAIUpdate )

public:
	CC3HordeAIUpdate( Thing *thing, const ModuleData *moduleData );

	virtual UpdateSleepTime update() override;

protected:
	virtual AIStateMachine *makeStateMachine() override;

private:
	Bool m_calls = FALSE;
};
