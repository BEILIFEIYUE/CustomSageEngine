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

// CC3CloneStoredObjectsSpecialPower.cpp -- Command & Conquer 3: Nod's decoy army (CC3CloneStoredObjectsSpecialPower.h)

#include "PreRTS.h"

#include "GameLogic/Module/CC3CloneStoredObjectsSpecialPower.h"
#include "GameLogic/Module/CC3StoreObjectsSpecialPower.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
CC3CloneStoredObjectsSpecialPower::CC3CloneStoredObjectsSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3CloneStoredObjectsSpecialPower( thing, moduleData ) { }
CC3CloneStoredObjectsSpecialPower::~CC3CloneStoredObjectsSpecialPower() { }

//-------------------------------------------------------------------------------------------------
Bool CC3CloneStoredObjectsSpecialPower::takeStored( std::vector<ObjectID> &out )
{
	CC3StoreObjectsSpecialPower *store = CC3StoreObjectsSpecialPower::withStored( getObject() );
	if (store == nullptr)
		return FALSE;
	out = store->stored();
	store->clearStored();
	return TRUE;
}
