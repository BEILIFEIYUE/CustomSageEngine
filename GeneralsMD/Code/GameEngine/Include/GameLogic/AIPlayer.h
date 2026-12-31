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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// AIPlayer.h
// Neutral computerized-opponent interface (CustomSageEngine)
// Author: Michael S. Booth, January 2002

#pragma once

#include "Common/GameMemory.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"

class AsciiString;
class BuildListInfo;
class Object;
class Player;
class SpecialPowerTemplate;
class Team;
class TeamPrototype;
class ThingTemplate;
class Waypoint;

/**
 * The computer-controlled opponent, whatever the game (CustomSageEngine): what the player and the scripts ask of him, the teams he makes and
 * what is saved of him. How he plays is his game's: ZHAIPlayer (ZHAIPlayer.h, AISkirmishPlayer.h) and RA3EngineAI (RA3EngineAIPlayer.h).
 */
class AIPlayer : public MemoryPoolObject,
								 public Snapshot
{
	MEMORY_POOL_GLUE_ABC( AIPlayer )

public:

	AIPlayer( Player *p );							///< constructor

	virtual void update() = 0;											///< simulates the behavior of a player

	virtual void newMap() = 0;											///< New map loaded call.

	/// Invoked when a unit I am training comes into existence
	virtual void onUnitProduced( Object *factory, Object *unit ) = 0;

	/// Invoked when a structure I am building comes into existence
	virtual void onStructureProduced( Object *factory, Object *structure ) = 0;

	virtual void buildSpecificAITeam(TeamPrototype *teamProto, Bool priorityBuild) = 0; ///< Builds this team immediately.

	virtual Bool isSkirmishAI() = 0;
	virtual Player *getAiEnemy() = 0;

	// CustomSageEngine: a game whose teams are begun when they are complete, their units equipped then
	virtual Bool isMakingTeam( const Team *team ) const {return false;}
	virtual void giveOrdered( Object *unit ) {}
	virtual void xferOrdered( Xfer *xfer, XferVersion version ) {}

public: // what Generals' scripts ask for; nothing in a game that has no such script

	virtual Bool computeSuperweaponTarget(const SpecialPowerTemplate *power, Coord3D *pos, Int playerNdx, Real weaponRadius) {return false;} ///< Calculates best pos for weapon given radius.
	virtual void buildAIBaseDefense(Bool flank) {} ///< Builds base defense on front or flank of base.
	virtual void buildAIBaseDefenseStructure(const AsciiString &thingName, Bool flank) {} ///< Builds base defense on front or flank of base.
	virtual void buildSpecificAIBuilding(const AsciiString &thingName) {} ///< Builds this building as soon as possible.
	virtual void recruitSpecificAITeam(TeamPrototype *teamProto, Real recruitRadius) {} ///< Builds this team immediately.
	virtual Bool checkBridges(Object *unit, Waypoint *way) {return false;}
	virtual void repairStructure(ObjectID structure) {}
	virtual void selectSkillset(Int skillset) {}
	virtual void buildBySupplies(Int minimumCash, const AsciiString &thingName ) {} ///< Builds a building by supplies.
	virtual void buildSpecificBuildingNearestTeam( const AsciiString &thingName, const Team *team ) {}
	virtual void buildUpgrade(const AsciiString &upgrade ) {} ///< Builds an upgrade.
	virtual Bool isSupplySourceSafe( Int minSupplies ) {return true;}	///< Is the nearest supply source safe?
	virtual Bool isSupplySourceAttacked() {return false;}	///< Is a supply source attacked?
	virtual void guardSupplyCenter( Team *team, Int minSupplies ) {}	///< Have the team guard a supply center.
	/// Calculates the closest construction zone location based on a template.
	virtual Bool calcClosestConstructionZoneLocation( const ThingTemplate *constructTemplate, Coord3D *location ) {return false;}

public:
	virtual Bool getBaseCenter(Coord3D *pos) const {return false;}
	/// Difficulty level for this player.
	GameDifficulty getAIDifficulty() const;
	void setAIDifficulty(GameDifficulty difficulty) {m_difficulty = difficulty;}
	/// A team is about to be destroyed.
	virtual void aiPreTeamDestroy( const Team *team ) {}
	virtual void setTeamDelaySeconds(Int delay) {}

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:

	Player *m_player;									///< the Player we represent
	GameDifficulty m_difficulty;
};
