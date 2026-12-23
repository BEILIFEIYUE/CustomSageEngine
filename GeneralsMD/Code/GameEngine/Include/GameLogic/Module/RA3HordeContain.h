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

#include "GameLogic/Module/RA3TransportContain.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
// RA3HordeContain -- standalone 1:1 module for HordeContain.xsd (IDA 0x007A3BC0, sizeof=748, hash=0x4758FED0)
//-------------------------------------------------------------------------------------------------
class RA3HordeContainModuleData : public RA3TransportContainModuleData
{
public:
	struct MemberSpec
	{
		AsciiString thing;
		Int count = 0;
	};
	struct RankSpec
	{
		Int id = 0;
		AsciiString thing;
		std::vector<Coord2D> places;
	};

	std::vector<MemberSpec> m_members;
	std::vector<RankSpec> m_ranks;
	std::vector<Int> m_releaseRanks;
	Bool m_useSlowHordeMovement;
	Real m_frontAngle;
	Real m_flankedDelaySeconds;
	Real m_flankedDurationSeconds;
	Real m_meleeAttackLeashDistance;
	UnsignedInt m_minimumHordeSize;
	AsciiString m_formation;

	RA3HordeContainModuleData();
	static void buildFieldParse( MultiIniFieldParse &p );
	static void parseMember( INI *ini, void *instance, void *store, const void *userData );
	static void parseRank( INI *ini, void *instance, void *store, const void *userData );
	static void parseInts( INI *ini, void *instance, void *store, const void *userData );
};

//-------------------------------------------------------------------------------------------------
class RA3HordeContain : public RA3TransportContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HordeContain, "RA3HordeContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3HordeContain, RA3HordeContainModuleData )

public:
	RA3HordeContain( Thing *thing, const ModuleData *moduleData );

	// IDA 25.5.1: Red Alert 3 HordeContain update runs in phase 1
	virtual Int getUpdatePhaseSlot() const override { return 1; }
	virtual Bool isEnclosingContainerFor( const Object * ) const override { return FALSE; }
	virtual UpdateSleepTime update() override;

	static RA3HordeContain *of( const Object *obj );
};
