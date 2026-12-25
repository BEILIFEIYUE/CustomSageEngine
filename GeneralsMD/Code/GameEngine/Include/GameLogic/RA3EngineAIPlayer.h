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

// RA3EngineAIPlayer.h ////////////////////////////////////////////////////////////////////////////
// OpenCNC: the engine's AIPlayer and AISkirmishPlayer as Red Alert 3 1.12 has them (815790, vtable C5A048; 815F30, vtable
// C5A0C0): Zero Hour's classes with what is different there, and nothing of it in Zero Hour's files. Every computer player
// has one of them, also beside Red Alert 3's own skirmish AI (RA3AIPlayer), which is another object (SkirmishAI.h).
//
//   update          82FAF0  the base, the teams ready, queued and to build, the bridge repair; no upgrades and skills
//   newMap          806EB0  AIPlayer: the build list's initial buildings only; AISkirmishPlayer: nothing (5FF8A0, retn)
//   isSkirmishAI    7A8B70  TRUE for both
//   checkBridges    707930  FALSE for both
//   the map's teams 834530 choice, 807360 whether, 7F8470 / 7F8300 with what, 8280A0 queued, 82F5A0 manned, 8229F0 trained,
//                   82E310 a unit comes, 828560 complete or given up, 822B90 started. GGC_RA3_TEAM_BUILD_OLD=1: Generals'
//   supply sources  815C40  the ore mines; a refinery is their center
//
// GGC_RA3_ENGINE_AI_OLD=1: as before the split. A player with a RA3AIPlayer: this one does nothing (RA3AIPlayer was his only
// AI object, with these functions empty); one without: Zero Hour's functions.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <map>
#include "Common/Team.h"	// (AIPlayer.h names TeamPrototype)
#include "GameLogic/AISkirmishPlayer.h"

/// what both classes have different from their Zero Hour ones
template <class Base>
class RA3EngineAI : public Base
{
public:
	virtual Bool computeSuperweaponTarget( const SpecialPowerTemplate *power, Coord3D *pos, Int playerNdx, Real weaponRadius ) override;
	virtual void update() override;
	virtual void onUnitProduced( Object *factory, Object *unit ) override;
	virtual void onStructureProduced( Object *factory, Object *structure ) override;
	virtual void buildSpecificAITeam( TeamPrototype *teamProto, Bool priorityBuild ) override;
	virtual void buildAIBaseDefense( Bool flank ) override;
	virtual void buildAIBaseDefenseStructure( const AsciiString &thingName, Bool flank ) override;
	virtual void buildSpecificAIBuilding( const AsciiString &thingName ) override;
	virtual void recruitSpecificAITeam( TeamPrototype *teamProto, Real recruitRadius ) override;
	virtual Bool isSkirmishAI() override;
	virtual Player *getAiEnemy() override;
	virtual Bool checkBridges( Object *unit, Waypoint *way ) override;
	virtual void repairStructure( ObjectID structure ) override;
	virtual void selectSkillset( Int skillset ) override;
	virtual Bool isMakingTeam( const Team *team ) const override;
	/// (75D6A0, 790A90) a unit made for a team has its upgrades and its rank as the team begins. GGC_RA3_TEAM_GIFTS_OLD=1: none
	virtual void giveOrdered( Object *unit ) override;
	virtual void xferOrdered( Xfer *xfer ) override;

protected:
	explicit RA3EngineAI( Player *p );

	virtual Bool getSupplySourceBoxes( Object *source, Int *boxes ) const override;
	virtual Bool hasUncountedSupplies( Object *source ) const override;
	virtual Bool isSupplyCenter( Object *bldg ) const override;

	std::map<ObjectID, Int> m_ordered;		///< the units made for a team that has not begun, and their entries in it (saved: xferOrdered)
	/// GGC_RA3_ENGINE_AI_OLD=1
	static Bool old();
	virtual void doTeamBuilding() override;
	virtual void checkQueuedTeams() override;
	virtual void checkReadyTeams() override;
	virtual Bool selectTeamToBuild() override;
	virtual Bool isAGoodIdeaToBuildTeam( TeamPrototype *proto ) override;
	virtual Bool startTraining( WorkOrder *order, Bool busyOK, AsciiString teamName ) override;
	virtual Bool selectTeamToReinforce( Int minPriority ) override;

	/// the teams are Red Alert 3's
	static Bool ownTeams();
	/// what keeps a team from being made
	enum Lack { LACKS_NOTHING, LACKS_MONEY, LACKS_FACTORY };
	Lack lackFor( TeamPrototype *proto, Bool idleFactory ) const;
	Bool canRecruit( TeamPrototype *proto ) const;		///< the least it needs is there already, or an idle factory and the money for the rest
	Int countRecruits( const ThingTemplate *thing ) const;
	Object *factoryFor( const ThingTemplate *thing, Bool busyOK ) const;	///< any of the player's, an idle one first
	void manTeams();									///< recruits and trains for all that are queued
	void toReady( TeamInQueue *team );
	/// the map gives it something to do: a build list, a team with a production condition or that is kept filled, one being made, a
	/// bridge to repair. GGC_RA3_ENGINE_AI_IDLE_OLD=1: always
	Bool hasWork() const;
	/// GGC_RA3_ENGINE_AI_OLD=1 and the player has a skirmish AI of the game's: this object does nothing
	Bool idle() const;
};

class RA3EngineAIPlayer : public RA3EngineAI<AIPlayer>
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EngineAIPlayer, "RA3EngineAIPlayer" )

public:
	RA3EngineAIPlayer( Player *p );
	virtual void newMap() override;
};

class RA3EngineSkirmishPlayer : public RA3EngineAI<AISkirmishPlayer>
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EngineSkirmishPlayer, "RA3EngineSkirmishPlayer" )

public:
	RA3EngineSkirmishPlayer( Player *p );
	virtual void newMap() override;
};
