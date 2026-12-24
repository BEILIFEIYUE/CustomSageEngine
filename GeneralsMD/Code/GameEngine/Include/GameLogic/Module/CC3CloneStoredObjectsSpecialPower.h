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

// CC3CloneStoredObjectsSpecialPower.h -- Command & Conquer 3: Nod's decoy army (1.9: 640C22). Red Alert 3's
// (RA3CloneStoredObjectsSpecialPower), of what its own CC3StoreObjectsSpecialPower has stored

#pragma once

#include "GameLogic/Module/RA3CloneStoredObjectsSpecialPower.h"

//-------------------------------------------------------------------------------------------------
class CC3CloneStoredObjectsSpecialPower : public RA3CloneStoredObjectsSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3CloneStoredObjectsSpecialPower, "CC3CloneStoredObjectsSpecialPower" )
	MAKE_CC3_MODULE_MACRO( CC3CloneStoredObjectsSpecialPower )

public:
	CC3CloneStoredObjectsSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual Bool takeStored( std::vector<ObjectID> &out ) override;
};
