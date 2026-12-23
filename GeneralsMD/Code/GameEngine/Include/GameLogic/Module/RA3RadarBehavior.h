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

#pragma once

#include "GameLogic/Module/CreateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3RadarBehaviorModuleData : public CreateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p) { CreateModuleData::buildFieldParse(p); }
};

//-------------------------------------------------------------------------------------------------
class RA3RadarBehavior : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RadarBehavior, "RA3RadarBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3RadarBehavior, RA3RadarBehaviorModuleData )

public:
	RA3RadarBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual void onDelete() override;
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

private:
	Bool m_giving;   ///< its owner has radar from it now
};
