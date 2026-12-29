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
// Desc: fallback SAGE 2.0 teams when GGC_*_OLD=1 or a map uses ScriptEngine without RA3Team / CC3Team, on neutral Team / TeamPrototype

#pragma once

#include "Common/Team.h"

class SageTeam : public Team
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageTeam, "SageTeamPool" )

public:
	SageTeam( TeamPrototype *proto, TeamID id );

	virtual void updateState() override;
	virtual void updateGenericScripts() override;
	virtual Object *getTeamTargetObject() override;
	virtual void runScript( const AsciiString &name ) override;
};

class SageTeamPrototype : public TeamPrototype
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageTeamPrototype, "SageTeamPrototypePool" )

public:
	SageTeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id );

	virtual Bool hasProductionActions() override;
	virtual void runProductionActions( Team *team = nullptr ) override;
	virtual Bool evaluateProductionCondition() override;
};
