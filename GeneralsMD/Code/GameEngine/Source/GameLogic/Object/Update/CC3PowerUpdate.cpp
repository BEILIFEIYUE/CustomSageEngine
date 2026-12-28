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

// CC3PowerUpdate.cpp -- Command & Conquer 3 1.9 PowerUpdate (0x66F1CA, 0x60D194)

#include "PreRTS.h"

#include "GameLogic/Module/CC3PowerUpdate.h"

//-------------------------------------------------------------------------------------------------
CC3PowerUpdate::CC3PowerUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3PowerUpdate(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3PowerUpdate::~CC3PowerUpdate()
{
}
