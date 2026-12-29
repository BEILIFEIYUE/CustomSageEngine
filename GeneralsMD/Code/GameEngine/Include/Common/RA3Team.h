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

// FILE: RA3Team.h
// Desc: Red Alert 3's teams (Team.h): their scripts are its own script engine's, and when they are run is 1.12's 842910

#pragma once

#include <map>

#include "Common/Team.h"

class AIPlayer;

class RA3Team : public Team
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3Team, "RA3TeamPool" )

public:
	RA3Team( TeamPrototype *proto, TeamID id );

	/** Otherwise than Generals':
		- a team its computer player still makes is not begun: no script of its yet;
		- an enemy is looked for every 8th frame, each team on its own; things INERT or MOVE_ONLY are none; the last one's death is "all clear";
		- its members count as long as they are there, the dying ones too, for its "destroyed" */
	virtual void updateState() override { if (hasPlace()) step( this ); }
	virtual Bool hasPlace() const override { return m_place < PLACES; }
	/// (851B40) and a computer player's "team<Name>", which is not his default team
	virtual Bool staysWhenEmpty() const override;
	virtual void updateGenericScripts() override;
	virtual Object *getTeamTargetObject() override { return target( this ); }
	virtual void runScript( const AsciiString &name ) override;
	/// (83CE30) one that lives and is no STRUCTURE, PROJECTILE or IGNORE_FOR_VICTORY; a MINE is one
	virtual Bool hasAnyUnits() const override;
	/// (83CFC0) one that lives and is no PROJECTILE or INERT; a MINE counts
	virtual Bool hasAnyObjects() const override;
	/// (83CBF0) a CLONED one is none of them
	virtual void countObjectsByThingTemplate( Int numTmplates, const ThingTemplate* const* things, Bool ignoreDead, Int *counts,
		Bool ignoreUnderConstruction = TRUE ) const override;

	/// where each team of the players stands among those of its prototype; and back, as a game is loaded: one that has no place there comes after
	/// the others, the older first
	static std::map<TeamID, Int> places();
	static void setPlaces( const std::map<TeamID, Int> &places );

	/// the same for any team of a SAGE 2.0 game (SageTeam.h)
	static void step( Team *team );
	/// (847D40) what the team attacks together: an aircraft too
	static Object *target( Team *team );
	/// (847F90) everybody inside its members comes out at once, as its player is out of the game
	static void empty( const Team *team );
	/** TEAM_ORDER: all its things in the order they joined it (839E90 -> 8311B0 puts each at the end, 8350D0 and 83DBF0 read from the start; E1). Its
		shots in flight are among them: Red Alert 3 leaves those out where it asks for units (83CE30, 83CFC0: KindOf PROJECTILE), nowhere else.
		GGC_RA3_TEAM_ORDER_OLD=1, Command & Conquer 3's and Kane's Wrath's: our list as it is, the last one first */
	static std::vector<Object *> membersInOrder( const Team *team );

	/// the map's teams go by step: Red Alert 3's rules and scripts. GGC_RA3_TEAM_STATE_OLD=1: Generals' way
	static Bool stepsOwnWay();
	/// they have target. GGC_RA3_TEAM_TARGET_OLD=1: Generals'
	static Bool targetsOwnWay();

protected:
	RA3Team( TeamPrototype *proto, TeamID id, Bool takeSlot );

	static AIPlayer *makerOf( const Team *team );
	static void giveEventList( const Team *team );
	static Bool seesEnemy( const Team *team );
	static Bool isIdle( const Team *team, Bool &anyone );

private:
	enum { PLACES = 32 };
	void takePlace();
	Int m_place = -1;		///< (84E750, E1; its store at 84E974, E2: the first empty one of 32) -1: GGC_RA3_TEAM_PLACES_OLD=1, the newest is the first

	static void begin( Team *team );
	static void runCreated( Team *team );
	static void countDown( Team *team );
};

class RA3TeamPrototype : public TeamPrototype
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TeamPrototype, "RA3TeamPrototypePool" )

public:
	RA3TeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id );

	virtual Bool hasProductionActions() override;
	virtual void runProductionActions( Team *team = nullptr ) override;
	virtual Bool evaluateProductionCondition() override;
};

/// a SAGE 2.0 game's: which of the classes a map's teams are of (RA3Team, or SageTeam)
class RA3TeamFactory : public TeamFactory
{
protected:
	virtual Team *makeTeam( TeamPrototype *proto, TeamID id ) override;
	virtual TeamPrototype *makePrototype( const AsciiString &name, Player *owner, Bool isSingleton, Dict *d, TeamPrototypeID id ) override;
	/// "player/team"
	virtual TeamPrototype *findByFullName( const AsciiString &name ) override;
};
