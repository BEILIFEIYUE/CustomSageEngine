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

// FILE: ZHTeam.h
// Desc: Generals' and Zero Hour's teams (Team.h): their scripts are ScriptEngine's

#pragma once

#include "Common/Team.h"

class ZHTeam : public Team
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHTeam, "TeamPool" )

public:
	ZHTeam( TeamPrototype *proto, TeamID id );

	virtual void updateState() override;
	virtual void updateGenericScripts() override;
	virtual Object *getTeamTargetObject() override;
	virtual void runScript( const AsciiString &name ) override;
};

class ZHTeamPrototype : public TeamPrototype
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHTeamPrototype, "TeamPrototypePool" )

public:
	ZHTeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id );

	virtual Bool hasProductionActions() override;
	virtual void runProductionActions( Team *team = nullptr ) override;
	virtual Bool evaluateProductionCondition() override;
};

class ZHTeamFactory : public TeamFactory
{
protected:
	virtual Team *makeTeam( TeamPrototype *proto, TeamID id ) override;
	virtual TeamPrototype *makePrototype( const AsciiString &name, Player *owner, Bool isSingleton, Dict *d, TeamPrototypeID id ) override;
};
