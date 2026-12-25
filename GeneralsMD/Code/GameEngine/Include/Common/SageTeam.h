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

// FILE: SageTeam.h
// Desc: the teams of a SAGE 2.0 game that are not Red Alert 3's yet (RA3Team.h): Command & Conquer 3's, those of a map with Generals'
// scripts, and Red Alert 3's with GGC_RA3_TEAM_STATE_OLD=1 or GGC_RA3_TEAM_TARGET_OLD=1. Each asks as it runs whose way it goes

#pragma once

#include "Common/ZHTeam.h"

class SageTeam : public ZHTeam
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageTeam, "SageTeamPool" )

public:
	SageTeam( TeamPrototype *proto, TeamID id );

	virtual void updateState() override;
	virtual void updateGenericScripts() override;
	virtual Object *getTeamTargetObject() override;
	virtual void runScript( const AsciiString &name ) override;
};

class SageTeamPrototype : public ZHTeamPrototype
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageTeamPrototype, "SageTeamPrototypePool" )

public:
	SageTeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id );

	virtual Bool hasProductionActions() override;
	virtual void runProductionActions( Team *team = nullptr ) override;
	virtual Bool evaluateProductionCondition() override;
};
