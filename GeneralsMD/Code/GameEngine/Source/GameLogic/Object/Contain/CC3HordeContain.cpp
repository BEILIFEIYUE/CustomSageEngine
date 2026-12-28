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

// CC3HordeContain.cpp -- Command & Conquer 3 / Kane's Wrath SAGE 2.0 derived squad container and member modules

#include "PreRTS.h"

#include "GameLogic/Module/CC3HordeContain.h"

//-------------------------------------------------------------------------------------------------
CC3HordeContain::CC3HordeContain( Thing *thing, const ModuleData *moduleData )
	: RA3HordeContain( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeContain::~CC3HordeContain()
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeMemberUpdate::CC3HordeMemberUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3HordeMemberUpdate( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeMemberUpdate::~CC3HordeMemberUpdate()
{
}
