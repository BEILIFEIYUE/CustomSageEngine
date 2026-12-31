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

// FILE: CC3Team.h
// Desc: Command & Conquer 3 1.9 and Kane's Wrath teams (Team: 0x4A9DAD, vtable 0xA3CC68; TeamPrototype: vtable 0xA3CC44;
// updateState: 0x49CA9B, ready check: 0x498D08, TeamTemplateInfo: 0x49FE10), inheriting from RA3Team / RA3TeamPrototype.
// CSE_CC3_TEAM_OLD=1: falls back to SageTeam / SageTeamPrototype.

#pragma once

#include "Common/RA3Team.h"

class CC3Team : public RA3Team
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3Team, "CC3TeamPool" )

public:
	CC3Team( TeamPrototype *proto, TeamID id );

	/// TRUE when Command & Conquer 3 / Kane's Wrath uses CC3Team / CC3TeamPrototype (CSE_CC3_TEAM_OLD != 1)
	static Bool active();
	/// (0x49FE10, E1) strips optional "GameObject:" prefix, maps unprefixed unit names to CC3_/KW_, and converts teamInitialIdleSeconds * 15 (0xB7E748)
	static void readMapKeys( Dict &team );

	virtual void updateState() override;
	virtual void updateGenericScripts() override;
	virtual void runScript( const AsciiString &name ) override;
};

class CC3TeamPrototype : public RA3TeamPrototype
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TeamPrototype, "CC3TeamPrototypePool" )

public:
	CC3TeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id );

	virtual Bool hasProductionActions() override;
	virtual void runProductionActions( Team *team = nullptr ) override;
	virtual Bool evaluateProductionCondition() override;
};
