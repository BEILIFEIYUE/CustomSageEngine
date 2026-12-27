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

#include "GameLogic/Module/RA3GarrisonContain.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
// RA3ContestableGarrisonContain -- standalone 1:1 module for ContestableGarrisonContain.xsd (IDA 0x007B3770)
//-------------------------------------------------------------------------------------------------
class RA3ContestableGarrisonContainModuleData : public RA3GarrisonContainModuleData
{
public:
	std::vector<AsciiString> m_requiredClearingStatus;
	std::vector<AsciiString> m_forbiddenContainerStatus;
	Real m_ejectSpeed;

	RA3ContestableGarrisonContainModuleData();
	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3ContestableGarrisonContain : public RA3GarrisonContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ContestableGarrisonContain, "RA3ContestableGarrisonContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ContestableGarrisonContain, RA3ContestableGarrisonContainModuleData )

public:
	RA3ContestableGarrisonContain( Thing *thing, const ModuleData *moduleData );

	Bool canContest( const Object *obj ) const;
	virtual Bool canAlwaysEnter( const Object *obj ) const override;
	virtual void addToContain( Object *rider ) override;
	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;

private:
	Bool hasRequired( const Object *obj ) const;
	void killFor( Object *who, const Object *killer );
	void throwOut( Object *who );

	// as before GGC_RA3_CONTEST_FIGHT_OLD
	Bool canContestOld( const Object *obj ) const;
	void addToContainOld( Object *rider );
	Bool isValidContainerForOld( const Object *obj, Bool checkCapacity ) const;
};
