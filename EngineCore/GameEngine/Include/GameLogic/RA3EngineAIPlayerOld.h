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

// RA3EngineAIPlayerOld.h /////////////////////////////////////////////////////////////////////////
// CustomSageEngine: a Red Alert 3 computer player on Generals' classes, only for CSE_RA3_ENGINE_AI_OLD=1 and CSE_RA3_TEAM_BUILD_OLD=1. It goes
// with those two switches.
//
// CSE_RA3_ENGINE_AI_OLD=1: a player with a RA3AIPlayer: this one does nothing (RA3AIPlayer was his only AI object, with these functions
// empty); one without: Generals' functions. CSE_RA3_TEAM_BUILD_OLD=1: the map's teams are made by Generals' rules
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/Team.h"	// (AIPlayer.h names TeamPrototype)
#include "GameLogic/AISkirmishPlayer.h"

template <class Base>
class RA3EngineAIOld : public Base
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
	virtual void xferOrdered( Xfer *xfer, XferVersion version ) override;

protected:
	explicit RA3EngineAIOld( Player *p ) : Base(p) {}

	virtual Bool getSupplySourceBoxes( Object *source, Int *boxes ) const override;
	virtual Bool hasUncountedSupplies( Object *source ) const override;
	virtual Bool isSupplyCenter( Object *bldg ) const override;

	Bool hasWork() const;
	/// CSE_RA3_ENGINE_AI_OLD=1 and the player has a skirmish AI of the game's: this object does nothing
	Bool idle() const;
};

class RA3EngineAIPlayerOld : public RA3EngineAIOld<ZHAIPlayer>
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EngineAIPlayerOld, "RA3EngineAIPlayerOld" )

public:
	RA3EngineAIPlayerOld( Player *p );
	virtual void newMap() override;

	/// one of the two switches is set
	static Bool wanted();
	/// legacy engine AI fallback when *_OLD switches are enabled
	static AIPlayer *createLegacy( Player *p, Bool skirmish );
};

class RA3EngineSkirmishPlayerOld : public RA3EngineAIOld<AISkirmishPlayer>
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EngineSkirmishPlayerOld, "RA3EngineSkirmishPlayerOld" )

public:
	RA3EngineSkirmishPlayerOld( Player *p );
	virtual void newMap() override;
};
