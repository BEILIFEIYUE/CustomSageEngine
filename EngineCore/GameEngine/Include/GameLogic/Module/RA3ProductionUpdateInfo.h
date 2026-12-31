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
// RA3ProductionUpdateInfo.h -- 1:1 module for ProductionUpdateInfoModule.xsd
// (retail ProductionUpdateInfo ctor 0x006E43F0, hash 0x1B337783).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

//-------------------------------------------------------------------------------------------------
class RA3ProductionUpdateInfoModuleData : public BehaviorModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ProductionUpdateInfo : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ProductionUpdateInfo, "RA3ProductionUpdateInfo" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ProductionUpdateInfo, RA3ProductionUpdateInfoModuleData )

public:
	RA3ProductionUpdateInfo( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3ProductionUpdateInfo *of( const Object *obj );

	enum { PAGES = 7 };
	Int getPlace( Int page ) const;
	void setPlace( Int page, Int place );
	static void carry( const Object *from, Object *to );

private:
	Int m_places[PAGES];	///< by the page of the build bar (its queue's type)
};
