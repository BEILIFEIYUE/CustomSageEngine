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
// OpenCNC: the engine's computer players as Red Alert 3 1.12 has them (AIPlayer: 815790, vtable C5A048; AISkirmishPlayer: 815F30, vtable
// C5A0C0), on the neutral AIPlayer. Every computer player has one of them, also beside Red Alert 3's own skirmish AI (RA3AIPlayer), which
// is another object (SkirmishAI.h).
//
//   update          82FAF0  the teams ready, queued and to build. Not here: the base (82F960, 82E5C0) and the bridge repair (82EE30), which
//                           only a map with a build list or a script would use, and no official map has either; no upgrades and skills
//   newMap          806EB0  AIPlayer: the build list's initial buildings only; AISkirmishPlayer: nothing (5FF8A0, retn)
//   isSkirmishAI    7A8B70  TRUE for both
//   checkBridges    707930  FALSE for both
//   getAiEnemy      8805C0 none; AISkirmishPlayer: 816270, looked for again every 5 seconds
//   the map's teams 834530 choice, 807360 whether, 7F8470 / 7F8300 with what, 8280A0 queued, 82F5A0 manned, 8229F0 trained,
//                   82E310 a unit comes, 828560 complete or given up, 822B90 started
//
// GGC_RA3_ENGINE_AI_OLD=1 or GGC_RA3_TEAM_BUILD_OLD=1: the classes of RA3EngineAIPlayerOld.h instead (SkirmishAI::createEngineAI)
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <map>
#include <set>
#include "Common/Team.h"	// (AIPlayer.h names TeamPrototype)
#include "GameLogic/AIPlayer.h"

/// what both have
class RA3EngineAI : public AIPlayer
{
	MEMORY_POOL_GLUE_ABC( RA3EngineAI )

public:
	virtual void update() override;
	virtual void onUnitProduced( Object *factory, Object *unit ) override;
	virtual void onStructureProduced( Object *factory, Object *structure ) override;
	virtual void buildSpecificAITeam( TeamPrototype *teamProto, Bool priorityBuild ) override;
	virtual Bool isSkirmishAI() override { return TRUE; }
	virtual Bool isMakingTeam( const Team *team ) const override;
	/// (75D6A0, 790A90) a unit made for a team has its upgrades and its rank as the team begins. GGC_RA3_TEAM_GIFTS_OLD=1: none
	virtual void giveOrdered( Object *unit ) override;
	virtual void xferOrdered( Xfer *xfer, XferVersion version ) override;

protected:
	RA3EngineAI( Player *p, Bool skirmish );

	const Bool m_skirmish;
	std::set<TeamID> m_made;		///< the teams it has put in its queue and that have not begun (saved: xferOrdered, version 2)
	std::map<ObjectID, Int> m_ordered;		///< the units made for a team that has not begun, and their entries in it (saved: xferOrdered)

	void doTeamBuilding();
	void checkQueuedTeams();
	void checkReadyTeams();
	Bool selectTeamToBuild();
	Bool isAGoodIdeaToBuildTeam( TeamPrototype *proto );
	Bool startTraining( WorkOrder *order, Bool busyOK, AsciiString teamName );
	Bool selectTeamToReinforce( Int minPriority );

	/// what keeps a team from being made
	enum Lack { LACKS_NOTHING, LACKS_MONEY, LACKS_FACTORY };
	Lack lackFor( TeamPrototype *proto, Bool idleFactory ) const;
	Bool canRecruit( TeamPrototype *proto ) const;		///< the least it needs is there already, or an idle factory and the money for the rest
	Int countRecruits( const ThingTemplate *thing ) const;
	/// the nearest one a team may take over, no farther than reach from there. GGC_RA3_TEAM_RECRUIT_OLD=1: Team::tryToRecruit
	Object *recruitNear( Team *team, const ThingTemplate *thing, const Coord3D &from, Real reach ) const;
	Object *factoryFor( const ThingTemplate *thing, Bool busyOK ) const;	///< any of the player's, an idle one first
	void manTeams();									///< recruits and trains for all that are queued
	const ThingTemplate *lackingIn( Team *team ) const;	///< (82E870)
	void recruitFor( Team *team, WorkOrder *order );	///< (82F5A0)
	Bool timeIsUp( TeamInQueue *team );				///< (828560) TRUE: it has left the queue
	Bool isComplete( TeamInQueue *team );			///< (828560) ... the same
	Bool starts( TeamInQueue *team );				///< (822B90) ... the same, of those that gather
	void toReady( TeamInQueue *team );
	/// the map gives it something to do: a team with a production condition or that is kept filled, or one being made.
	/// GGC_RA3_ENGINE_AI_IDLE_OLD=1: always
	Bool hasWork() const;
};

class RA3EngineAIPlayer : public RA3EngineAI
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EngineAIPlayer, "RA3EngineAIPlayer" )

public:
	RA3EngineAIPlayer( Player *p );
	virtual void newMap() override;
	virtual Player *getAiEnemy() override { return nullptr; }
};

class RA3EngineSkirmishPlayer : public RA3EngineAI
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EngineSkirmishPlayer, "RA3EngineSkirmishPlayer" )

public:
	RA3EngineSkirmishPlayer( Player *p );
	virtual void newMap() override {}
	virtual Player *getAiEnemy() override;

protected:
	virtual void xfer( Xfer *xfer ) override;

private:
	void lookForEnemy();

	Player *m_enemy = nullptr;
	UnsignedInt m_nextEnemyLook = 0;
	// of the save's layout only: how many base defenses Generals' has built, and their angles
	Int m_baseDefenses[2];
	Real m_baseDefenseAngles[6];
};
