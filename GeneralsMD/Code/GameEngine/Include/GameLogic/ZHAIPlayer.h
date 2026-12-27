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

// ZHAIPlayer.h -- Generals' and Zero Hour's computer player (AIPlayer.h): the build list, the teams, the upgrades and the skills.
// AISkirmishPlayer (AISkirmishPlayer.h) is his skirmish one.

#pragma once

#include "GameLogic/AIPlayer.h"

class ZHAIPlayer : public AIPlayer
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHAIPlayer, "AIPlayer"  )

public:

	ZHAIPlayer( Player *p );							///< constructor

	virtual Bool computeSuperweaponTarget(const SpecialPowerTemplate *power, Coord3D *pos, Int playerNdx, Real weaponRadius) override; ///< Calculates best pos for weapon given radius.

public: // AIPlayer interface, may be overridden by AISkirmishPlayer.  jba.

	virtual void update() override;
	virtual void newMap() override;
	virtual void onUnitProduced( Object *factory, Object *unit ) override;
	virtual void onStructureProduced( Object *factory, Object *structure ) override;
	virtual void buildSpecificAITeam(TeamPrototype *teamProto, Bool priorityBuild) override;
	virtual void buildAIBaseDefense(Bool flank) override;
	virtual void buildAIBaseDefenseStructure(const AsciiString &thingName, Bool flank) override;
	virtual void buildSpecificAIBuilding(const AsciiString &thingName) override;
	virtual void recruitSpecificAITeam(TeamPrototype *teamProto, Real recruitRadius) override;
	virtual Bool isSkirmishAI() override {return false;}
	virtual Player *getAiEnemy() override {return nullptr;}	///< Solo AI attacks based on scripting.  Only skirmish auto-acquires an enemy at this point.  jba.
	virtual void repairStructure(ObjectID structure) override;
	virtual void selectSkillset(Int skillset) override;

	virtual void buildBySupplies(Int minimumCash, const AsciiString &thingName ) override;
	virtual void buildSpecificBuildingNearestTeam( const AsciiString &thingName, const Team *team ) override;
	virtual void buildUpgrade(const AsciiString &upgrade ) override;
	virtual Bool isSupplySourceSafe( Int minSupplies ) override;
	virtual Bool isSupplySourceAttacked() override;
	virtual void guardSupplyCenter( Team *team, Int minSupplies ) override;
	virtual Bool calcClosestConstructionZoneLocation( const ThingTemplate *constructTemplate, Coord3D *location ) override;

	Bool isLocationSafe( const Coord3D *pos, const ThingTemplate *tthing);

protected:

	virtual void doBaseBuilding();
	virtual void checkReadyTeams();
	virtual void checkQueuedTeams();
	virtual void doTeamBuilding();
	virtual void doUpgradesAndSkills();
	virtual Object *findDozer(const Coord3D *pos);
	virtual void queueDozer();
	virtual Bool selectTeamToBuild();			///< determine the next team to build
	virtual Bool selectTeamToReinforce( Int minPriority );			///< determine the next team to reinforce
	virtual Bool startTraining( WorkOrder *order, Bool busyOK, AsciiString teamName);	///< find a production building that can handle the order, and start building
	virtual Bool isAGoodIdeaToBuildTeam( TeamPrototype *proto );		///< return true if team should be built
	virtual void processBaseBuilding();		///< do base-building behaviors
	virtual void processTeamBuilding();		///< do team-building behaviors
 	static Int getPlayerSuperweaponValue( Coord3D *center, Int playerNdx, Real radius, Bool includeMilitaryUnits = TRUE );

	// OpenCNC: what gathers and holds supplies, for a game whose supply sources are other modules
	virtual Bool getSupplySourceBoxes( Object *source, Int *boxes ) const;	///< the boxes a supply source has left; false: it is none
	virtual Bool hasUncountedSupplies( Object *source ) const {return false;}	///< it still gives something with no boxes left
	virtual Bool isSupplyCenter( Object *bldg ) const;	///< the building takes supplies in

protected:
	Bool isPossibleToBuildTeam( TeamPrototype *proto, Bool requireIdleFactory, Bool &needMoney );		///< return true if team can be considered for building
	Object *buildStructureNow(const ThingTemplate *bldgPlan, BuildListInfo *info );		///< Build a base buiding.
	Object *buildStructureWithDozer(const ThingTemplate *bldgPlan, BuildListInfo *info );		///< Build a base buiding.
	void computeCenterAndRadiusOfBase(Coord3D *center, Real *radius);
	Object *findFactory(const ThingTemplate *thing, Bool busyOK); ///< Find a factory to build a unit.  If force is true, may return a busy factory.
	void queueUnits();						///< Check the team build list, & queue up units at any idle factories.
	void checkForSupplyCenter( BuildListInfo *info, Object *bldg);
 	void queueSupplyTruck();
	void updateBridgeRepair();
	Bool dozerInQueue();
	Object *findSupplyCenter(Int minSupplies);
};
