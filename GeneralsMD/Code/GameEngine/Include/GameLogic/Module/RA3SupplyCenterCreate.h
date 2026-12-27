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

// RA3SupplyCenterCreate.h -- a refinery the players' harvesters know of, from when it is built (SupplyCenterCreate; Red Alert 3
// 1.12: 7E1CC0, 6D6F70; Command & Conquer 3 1.9: 5C2E4A, the same). Red Alert 3's own data has none: its refineries are
// QueueDocks.

#pragma once

#include "GameLogic/Module/CreateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3SupplyCenterCreate : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SupplyCenterCreate, "RA3SupplyCenterCreate" )
	MAKE_STANDARD_MODULE_MACRO( RA3SupplyCenterCreate )

public:
	RA3SupplyCenterCreate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
};
