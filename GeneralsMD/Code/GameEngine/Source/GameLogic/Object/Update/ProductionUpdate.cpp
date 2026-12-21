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

// FILE: ProductionUpdate.cpp /////////////////////////////////////////////////////////////////////
// Author: Colin Day, March 2002
// Desc:   This module allows things to be "constructed" from a building
///////////////////////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/BitFlagsIO.h"
#include "Common/BuildAssistant.h"
#include "Common/CRCDebug.h"
#include "Common/GameState.h"
#include "Common/OpenCNCRules.h"
#include "Common/Player.h"
#include "Common/Radar.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (rules 4, E148 12-04, GOA-1: MC JUST_BUILT)
#include "GameClient/Eva.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"	// (rules 4, E83 11-29, AM-9: the factory's PRODUCTION modifier)
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, MC-1: Pathfinder::ra3Rules4Game)
#include "Common/ProductionPrerequisite.h"
#include "GameLogic/Module/RA3Upgrades.h"	// (rules 4, E91 11-29, GD-5: RA3TechUpgradeReceiver::ra3TechSourceOn)
#include "GameLogic/ExperienceTracker.h"	// (rules 4, E151 12-05, XP-2: the factory's experience)


// PUBLIC /////////////////////////////////////////////////////////////////////////////////////////

static const ModelConditionFlagType theOpeningFlags[DOOR_COUNT_MAX] =
{
	MODELCONDITION_DOOR_1_OPENING,
	MODELCONDITION_DOOR_2_OPENING,
	MODELCONDITION_DOOR_3_OPENING,
	MODELCONDITION_DOOR_4_OPENING
};

static const ModelConditionFlagType theClosingFlags[DOOR_COUNT_MAX] =
{
	MODELCONDITION_DOOR_1_CLOSING,
	MODELCONDITION_DOOR_2_CLOSING,
	MODELCONDITION_DOOR_3_CLOSING,
	MODELCONDITION_DOOR_4_CLOSING
};

static const ModelConditionFlagType theWaitingOpenFlags[DOOR_COUNT_MAX] =
{
	MODELCONDITION_DOOR_1_WAITING_OPEN,
	MODELCONDITION_DOOR_2_WAITING_OPEN,
	MODELCONDITION_DOOR_3_WAITING_OPEN,
	MODELCONDITION_DOOR_4_WAITING_OPEN
};

static const ModelConditionFlagType theWaitingToCloseFlags[DOOR_COUNT_MAX] =
{
	MODELCONDITION_DOOR_1_WAITING_TO_CLOSE,
	MODELCONDITION_DOOR_2_WAITING_TO_CLOSE,
	MODELCONDITION_DOOR_3_WAITING_TO_CLOSE,
	MODELCONDITION_DOOR_4_WAITING_TO_CLOSE
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ProductionUpdateModuleData::ProductionUpdateModuleData()
{
	// someday, might need separate times for each door. but not yet.
	m_numDoorAnimations = 0;
	m_doorOpeningTime = 0;
	m_doorWaitOpenTime = 0;
	m_doorClosingTime = 0;
	m_constructionCompleteDuration = 0;
	m_quantityModifiers.clear();
	m_maxQueueEntries = 9;
	m_disabledTypesToProcess = MAKE_DISABLED_MASK(DISABLED_HELD);
	m_ra3DoorOpeningTimeR4 = 0;
	m_ra3DoorWaitOpenTimeR4 = 0;
	m_ra3DoorClosingTimeR4 = 0;
	m_ra3DoorTimesR4 = FALSE;
	m_ra3GiveNoXP = FALSE;	// (rules 4, E151 12-05, XP-2)
	m_ra3NewObjectFadeInFrames = 0;
}

//-------------------------------------------------------------------------------------------------
/*static*/ //-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.5): RA3GiveUpgrade = <the factory's upgrade> <the one what it makes gets> */
//-------------------------------------------------------------------------------------------------
void ProductionUpdateModuleData::parseRA3GiveUpgrade( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	std::vector<std::pair<AsciiString, AsciiString> > *pairs = (std::vector<std::pair<AsciiString, AsciiString> > *)store;
	const AsciiString required = ini->getNextToken();
	const AsciiString provided = ini->getNextToken();
	pairs->push_back(std::make_pair(required, provided));
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E90 11-29, T42-3) DoorOpeningTimeR4 / DoorWaitOpenTimeR4 / DoorCloseTimeR4 = <milliseconds>: as the
	Generals keys (rounded up to frames), noted as given (the import writes the original's truncated frames) */
//-------------------------------------------------------------------------------------------------
void ProductionUpdateModuleData::parseRA3DoorTimeR4( INI* ini, void *instance, void *store, const void *userData )
{
	INI::parseDurationUnsignedInt( ini, instance, store, userData );
	((ProductionUpdateModuleData*)instance)->m_ra3DoorTimesR4 = TRUE;
}

void ProductionUpdateModuleData::parseAppendQuantityModifier( INI* ini, void *instance, void *store, const void* /*userData*/ )
{
	ProductionUpdateModuleData* data = (ProductionUpdateModuleData*)instance;
	const char* name = ini->getNextToken();
	const char* countStr = ini->getNextTokenOrNull();
	Int count = countStr ? INI::scanInt(countStr) : 1;

	QuantityModifier qm;
	qm.m_quantity = count;
	qm.m_templateName.set( name );
	data->m_quantityModifiers.push_back( qm );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/*static*/ void ProductionUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  UpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "MaxQueueEntries",	INI::parseInt, nullptr, offsetof( ProductionUpdateModuleData, m_maxQueueEntries ) },
		{ "NumDoorAnimations",	INI::parseInt, nullptr, offsetof( ProductionUpdateModuleData, m_numDoorAnimations ) },
		{ "DoorOpeningTime", INI::parseDurationUnsignedInt, nullptr, offsetof( ProductionUpdateModuleData, m_doorOpeningTime ) },
		{ "DoorWaitOpenTime", INI::parseDurationUnsignedInt, nullptr, offsetof( ProductionUpdateModuleData, m_doorWaitOpenTime ) },
		{ "DoorCloseTime", INI::parseDurationUnsignedInt, nullptr, offsetof( ProductionUpdateModuleData, m_doorClosingTime ) },
		{ "ConstructionCompleteDuration", INI::parseDurationUnsignedInt, nullptr, offsetof( ProductionUpdateModuleData, m_constructionCompleteDuration ) },
		{ "QuantityModifier",	parseAppendQuantityModifier, nullptr, offsetof( ProductionUpdateModuleData, m_quantityModifiers ) },
		{ "DisabledTypesToProcess",	DisabledMaskType::parseFromINI, nullptr, offsetof( ProductionUpdateModuleData, m_disabledTypesToProcess ) },
		{ "RA3GiveUpgrade",	parseRA3GiveUpgrade, nullptr, offsetof( ProductionUpdateModuleData, m_ra3GiveUpgrades ) },
		{ "DoorOpeningTimeR4", parseRA3DoorTimeR4, nullptr, offsetof( ProductionUpdateModuleData, m_ra3DoorOpeningTimeR4 ) },
		{ "DoorWaitOpenTimeR4", parseRA3DoorTimeR4, nullptr, offsetof( ProductionUpdateModuleData, m_ra3DoorWaitOpenTimeR4 ) },
		{ "DoorCloseTimeR4", parseRA3DoorTimeR4, nullptr, offsetof( ProductionUpdateModuleData, m_ra3DoorClosingTimeR4 ) },
		{ "RA3GiveNoXP", INI::parseBool, nullptr, offsetof( ProductionUpdateModuleData, m_ra3GiveNoXP ) },	// (rules 4, E151 12-05, XP-2)
		{ "RA3NewObjectFadeInTime", INI::parseDurationUnsignedInt, nullptr, offsetof( ProductionUpdateModuleData, m_ra3NewObjectFadeInFrames ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);

}

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ProductionEntry::ProductionEntry()
{

	m_type = PRODUCTION_INVALID;
	m_objectToProduce = nullptr;
	m_upgradeToResearch = nullptr;
	m_productionID = (ProductionID)1;
	m_percentComplete = 0.0f;
	m_framesUnderConstruction = 0;
	m_next = nullptr;
	m_prev = nullptr;
	m_productionQuantityProduced = 0;
	m_productionQuantityTotal = 0;
	m_ra3OnHold = FALSE;
	m_ra3PaysAsBuilt = FALSE;
	m_ra3Cost = 0;
	m_ra3Paid = 0;
}

//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::ra3PaysAsBuilt( const Object *factory )
{
	const Bool payOld = GGC_LOGIC_ENV("GGC_RA3_PAY_OLD") && GGC_LOGIC_ENV("GGC_RA3_PAY_OLD")[0] == '1';
	return !payOld && factory && OpenCNCRules::ruleSetOf( factory ) == OpenCNCRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E83 11-29, UG-1): see ProductionUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::ra3UpgradePaysAsBuilt( const Object *factory )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_PAY_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1') && factory &&
	       OpenCNCRules::ruleSetOf( factory ) == OpenCNCRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E90 11-29, R42C-9b): see ProductionUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::ra3HoldByType()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_PROD_HOLD_SKIP_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E148 12-04, GOA-1 / R44A-13 / R45B-7) GGC_RA3_JUSTBUILT_HELD_OLD=1, or not rules 4: no HELD at the exit */
//-------------------------------------------------------------------------------------------------
static Bool ra3JustBuiltHeldOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_JUSTBUILT_HELD_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static Bool ra3SpawnProduceFadeOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SPAWN_PRODUCE_FADE_OLD");
	return !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E151 12-05, XP-2: claude_docs/xppkg2_1205.md; 7BA770, E1: its GiveNoXP (+0x50), 6FA360, 743920(the factory's
	tracker, the value, 1, 1, 1, 0)) the factory gains that much experience for what it made: not with GiveNoXP, only when it takes
	experience (IsTrainable or a sink; TEMPORARILY_DEFECTED: no setter, not looked at), scaled as from a kill (its scalar).
	GGC_RA3_VET_PRODUCE_XP_OLD=1, or not rules 4: none, as before */
static void ra3GiveProduceXP( const ProductionUpdateModuleData *d, Object *factory, Int amount )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_VET_PRODUCE_XP_OLD");
	if( !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') )
		return;
	if( d == nullptr || d->m_ra3GiveNoXP || factory == nullptr || amount <= 0 )
		return;
	ExperienceTracker *xp = factory->getExperienceTracker();
	if( xp != nullptr && xp->isAcceptingExperiencePoints() )
		xp->addExperiencePoints( amount, TRUE );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ProductionEntry::~ProductionEntry()
{

}

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ProductionUpdate::ProductionUpdate( Thing *thing, const ModuleData* moduleData ) :
									UpdateModule( thing, moduleData )
{

	m_productionQueue = nullptr;
	m_productionQueueTail = nullptr;
	m_productionCount = 0;
	m_uniqueID = (ProductionID)1;
	for (Int i = 0; i < DOOR_COUNT_MAX; ++i)
	{
		m_doors[i].m_doorOpenedFrame = 0;
		m_doors[i].m_doorWaitOpenFrame = 0;
		m_doors[i].m_doorClosedFrame = 0;
		m_doors[i].m_holdOpen = false;
	}
	m_constructionCompleteFrame = 0;
	m_clearFlags.clear();
	m_setFlags.clear();
	m_flagsDirty = FALSE;
	m_specialPowerConstructionCommandButton = nullptr;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ProductionUpdate::~ProductionUpdate()
{

	// destroy any queued productions
	ProductionEntry *production;
	while( m_productionQueue )
	{

		production = m_productionQueue;
		removeFromProductionQueue( production );
		// TheSuperHackers @fix Mauller 13/04/2025 Delete instance of production item
		deleteInstance(production);

	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
CanMakeType ProductionUpdate::canQueueUpgrade( const UpgradeTemplate *upgrade ) const
{
	if (m_productionCount >= getProductionUpdateModuleData()->m_maxQueueEntries)
		return CANMAKE_QUEUE_FULL;

	return CANMAKE_OK;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
CanMakeType ProductionUpdate::canQueueCreateUnit( const ThingTemplate *unitType ) const
{
	/// @todo srj -- this is horrible, but the "right" way to do it is to move
	// ProductionUpdate to be part of ParkingPlaceBehavior, which I don't currently
	// have time for...
	ParkingPlaceBehaviorInterface* pp = nullptr;
	for (BehaviorModule** i = getObject()->getBehaviorModules(); *i; ++i)
	{
		if ((pp = (*i)->getParkingPlaceBehaviorInterface()) != nullptr)
		{
			if (pp->shouldReserveDoorWhenQueued(unitType) && !pp->hasAvailableSpaceFor(unitType))
				return CANMAKE_PARKING_PLACES_FULL;
		}
	}

	// OpenCNC (rules 4, R38-11 (3); IDA round 38 B, E2: 6F48F0 / 723F50) Red Alert 3's limit of aircraft of KindOf
	// LIMITED_PRODUCTION_AIRCRAFT is the player's: its airfields' LimitedProductionAircraftSpots together, against those
	// it has and has queued (ParkingPlaceBehavior::ra3AircraftSpotsFull; GGC_RA3_AIRCRAFT_SPOTS_OLD=1: none, the pads alone)
	if (ParkingPlaceBehavior::ra3AircraftSpotsFull(getObject()->getControllingPlayer(), unitType))
		return CANMAKE_PARKING_PLACES_FULL;

	if (m_productionCount >= getProductionUpdateModuleData()->m_maxQueueEntries)
		return CANMAKE_QUEUE_FULL;

	return CANMAKE_OK;

}

//-------------------------------------------------------------------------------------------------
/** Queue an upgrade to be produced */
//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::queueUpgrade( const UpgradeTemplate *upgrade )
{

	// sanity
	if( upgrade == nullptr )
		return FALSE;

	// get the player
	Player *player = getObject()->getControllingPlayer();

	// sanity check to make sure we can build this upgrade
	if( upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER &&
			!ra3UpgradePaysAsBuilt( getObject() ) && TheUpgradeCenter->canAffordUpgrade( player, upgrade ) == FALSE )
		return FALSE;
	else if( upgrade->getUpgradeType() == UPGRADE_TYPE_OBJECT &&
					 (getObject()->hasUpgrade( upgrade ) == TRUE ||
					  getObject()->affectedByUpgrade( upgrade ) == FALSE) )
		return FALSE;

	// you cannot queue the production of an upgrade twice in this queue
	if( isUpgradeInQueue( upgrade ) == TRUE )
		return FALSE;

	// STOP cheaters by making sure they can actually build this
	if( !getObject()->canProduceUpgrade(upgrade) )
		return FALSE;

	// OpenCNC (Red Alert 3, 2026-10-30): what the player must have for it (its GameDependency: Advanced Clearance a
	// refinery); none for Generals' upgrades
	if( !upgrade->ra3Allows( getObject() ) )
		return FALSE;

	//
	// you cannot queue a player upgrade production if you are producing one already somewhere else
	// (or that somewhere else could even possibly be here)
	//
	if( upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER &&
      (player->hasUpgradeComplete( upgrade ) || player->hasUpgradeInProduction( upgrade )) )
		return FALSE;

	if (m_productionCount >= getProductionUpdateModuleData()->m_maxQueueEntries)
	{
		DEBUG_CRASH(("Production Queue is full... how did we get here?"));
		return FALSE;
	}

	// take the cost for the build away from the player
	Money *money = player->getMoney();
	// OpenCNC (rules 4, E83 11-29, UG-1; 7898A0, E1 + E2: the entry's +48 = 547140's price, nothing withdrawn) queued, its price
	// is only noted; it is paid for step by step as it is made (update). GGC_RA3_UPGRADE_PAY_OLD=1: all now, as before
	const Bool ra3Pays = ra3UpgradePaysAsBuilt( getObject() );
	if( !ra3Pays )
		money->withdraw( upgrade->calcCostToBuild( player ) );

	// allocate a new production entry
	ProductionEntry *production = newInstance(ProductionEntry);

	// assign production entry data
	production->m_type = PRODUCTION_UPGRADE;
	production->m_upgradeToResearch = upgrade;
	production->m_productionID = PRODUCTIONID_INVALID;  // not needed for upgrades, you can only have one of
																	 // this type in the queue
	if( ra3Pays )
	{
		production->m_ra3PaysAsBuilt = TRUE;
		production->m_ra3Cost = upgrade->calcCostToBuild( player );
		production->m_ra3Paid = 0;
	}

	// tie to the end of the production queue
	addToProductionQueue( production );

	// add this upgrade as in progress in the player
	player->addUpgrade( upgrade, UPGRADE_STATUS_IN_PRODUCTION );

	if( TheGlobalData && TheGlobalData->m_ra3Only && TheEva )
		TheEva->playRA3Upgrade( upgrade, "productionStarted", player );

	return TRUE;  // queued

}

//-------------------------------------------------------------------------------------------------
/** Cancel an upgrade being produced here */
//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::cancelUpgrade( const UpgradeTemplate *upgrade )
{
	// sanity
	if( upgrade == nullptr )
		return FALSE;

	//
	// find the production entry for this upgrade in the queue here, there can only be one
	// of this type in the queue
	//
	ProductionEntry *production;
	for( production = m_productionQueue; production; production = production->m_next )
	{
		if( production->m_type == PRODUCTION_UPGRADE &&
				production->m_upgradeToResearch == upgrade )
		{
			return cancelUpgrade( production );
		}

	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Queue the production of a unit.  Returns TRUE if unit was added to queue, FALSE if it
	* was not */
//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::queueCreateUnit( const ThingTemplate *unitType, ProductionID productionID )
{
	const ProductionUpdateModuleData *data = getProductionUpdateModuleData();

	// if we can't create the unit do nothing
	const CanMakeType canMake = TheBuildAssistant->canMakeUnit( getObject(), unitType );
	if( canMake != CANMAKE_OK )
	{
		// OpenCNC (Red Alert 3, R6.10 (3)): the announcer: the queue full (the thing's EvaEventArray)
		if( canMake == CANMAKE_QUEUE_FULL && TheGlobalData->m_ra3Only && TheEva )
			TheEva->playRA3Of( unitType, "cannotBuildDueToFullBuildQueue", getObject()->getControllingPlayer() );
		return FALSE;
	}

	ExitDoorType exitDoor = DOOR_NONE_AVAILABLE;

	/// @todo srj -- this is horrible, but the "right" way to do it is to move
	// ProductionUpdate to be part of ParkingPlaceBehavior, which I don't currently
	// have time for...
	ParkingPlaceBehaviorInterface* pp = nullptr;
	for (BehaviorModule** i = getObject()->getBehaviorModules(); *i; ++i)
	{
		if ((pp = (*i)->getParkingPlaceBehaviorInterface()) != nullptr)
		{
			if (pp->shouldReserveDoorWhenQueued(unitType))
			{
				ExitInterface* exitInterface = getObject()->getObjectExitInterface();
				if (exitInterface)
				{
					exitDoor = exitInterface->reserveDoorForExit(unitType, nullptr);
				}
				if (exitDoor == DOOR_NONE_AVAILABLE)
				{
					return FALSE;
				}
				break;
			}
		}
	}

	if (m_productionCount >= getProductionUpdateModuleData()->m_maxQueueEntries)
	{
		DEBUG_CRASH(("Production Queue is full... how did we get here?"));
		return FALSE;
	}

	// take the cost for the build away from the player
	Player *player = getObject()->getControllingPlayer();
	Money *money = player->getMoney();
	// OpenCNC (Red Alert 3, IDA round 15, 15.6.5: 723F50): queued, a unit's price is only noted; it is paid for step by
	// step as it is made (update)
	const Bool paysAsBuilt = ra3PaysAsBuilt( getObject() );
	const Int cost = unitType->calcCostToBuild( player );
	if( !paysAsBuilt )
		money->withdraw( cost );

	// allocate a new production entry
	ProductionEntry *production = newInstance(ProductionEntry);
	production->m_ra3PaysAsBuilt = paysAsBuilt;
	production->m_ra3Cost = cost;
	production->m_ra3Paid = paysAsBuilt ? 0 : cost;

	// Check to see if there is a quantity modifier entry. What this means is if we are building a particular unit
	// and it has a modifier, we build that number of objects instead of just one. A good example is the Chinese
	// barracks building redguards -- they are built 4 at a time, but the user or script only pays for one and
	// builds four for that price!
	production->m_productionQuantityTotal = 1;
	production->m_productionQuantityProduced = 0;
	for( std::vector<QuantityModifier>::const_iterator it = data->m_quantityModifiers.begin(); it != data->m_quantityModifiers.end(); ++it )
  {
		const ThingTemplate* productionTemplate = TheThingFactory->findTemplate( it->m_templateName );
		if( productionTemplate && productionTemplate->isEquivalentTo( unitType ) )
		{
			production->m_productionQuantityTotal = it->m_quantity;
			break;
		}
	}

	// assign production entry data
	production->m_type = PRODUCTION_UNIT;
	production->m_objectToProduce = unitType;
	production->m_productionID = productionID;
	production->m_exitDoor = exitDoor;

	// tie to the end of the production queue
	addToProductionQueue( production );

	// OpenCNC (Red Alert 3, R6.9 (3)): what the announcer says about it (its EvaEventArray): its training started
	if( TheGlobalData->m_ra3Only && TheEva )
		TheEva->playRA3Of( unitType, "productionStarted", player );

	return TRUE;  // unit queued

}

//-------------------------------------------------------------------------------------------------
/** Cancel the construction of the unit with the matching production ID */
//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::cancelUnitCreate( ProductionID productionID )
{

	// search for the production entry in our queue
	ProductionEntry *production;
	for( production = m_productionQueue; production; production = production->m_next )
	{
		// are we at the one we want get rid of it
		if( production->m_productionID == productionID )
		{
			return cancelUnitCreate( production );
		}
	}

	return FALSE;

}

//-------------------------------------------------------------------------------------------------
/** Cancel all production of type unitType */
//-------------------------------------------------------------------------------------------------
void ProductionUpdate::cancelAllUnitsOfType( const ThingTemplate *unitType)
{

	// search for the production entry in our queue
	ProductionEntry *production;
	for( production = m_productionQueue; production; )
	{

		// are we at the one we want get rid of it
		if( production->getProductionType() == PRODUCTION_UNIT &&
		    production->getProductionObject() == unitType )
		{
			ProductionEntry *temp = production->m_next;

			// cancel the production
			cancelUnitCreate( production );

			// advance
			production = temp;

		}
		else
		{

			// advance
			production = production->m_next;

		}

	}

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E90 11-29, T42-3) rules 4 and GGC_RA3_DOOR_TRUNC_OLD not set: the door's times as the original's,
	truncated (updateDoors) */
//-------------------------------------------------------------------------------------------------
static Bool ra3DoorTruncOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DOOR_TRUNC_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** Update the door behavior */
//-------------------------------------------------------------------------------------------------
void ProductionUpdate::updateDoors()
{
	const ProductionUpdateModuleData *d = getProductionUpdateModuleData();

	UnsignedInt now = TheGameLogic->getFrame();
	// OpenCNC (rules 4, E90 11-29, T42-3; 70F600, E2: fldcw 0xC00, trunc(G x 15 x seconds)) the door's three times truncated to
	// frames as the original's (the import's ...R4 keys: 0.66 s -> 9, the unit out 10 frames after it is done; t42u f1622 ->
	// f1632, E3; the waits 1 s / 3 s the same 15 / 45 either way); G STAND-IN 1 (as ExitDelayR4). GGC_RA3_DOOR_TRUNC_OLD=1 (or
	// none imported): the milliseconds rounded up, as before (0.66 s -> 10: out 11 frames after)
	const Bool doorR4 = d->m_ra3DoorTimesR4 && ra3DoorTruncOn();
	const UnsignedInt openingTime = doorR4 ? d->m_ra3DoorOpeningTimeR4 : d->m_doorOpeningTime;
	const UnsignedInt waitOpenTime = doorR4 ? d->m_ra3DoorWaitOpenTimeR4 : d->m_doorWaitOpenTime;
	const UnsignedInt closingTime = doorR4 ? d->m_ra3DoorClosingTimeR4 : d->m_doorClosingTime;
	for (Int i = 0; i < DOOR_COUNT_MAX; ++i)
	{
		//
		// if we have an open door, see if enough time has passed for us to close it ... likewise
		// if we were closing a door we will clear the closing condition after an amount of time
		// has passed
		//
		if( m_doors[i].m_doorOpenedFrame )
		{

			if( now - m_doors[i].m_doorOpenedFrame > openingTime )
			{

				// set our frame markers for door states
				m_doors[i].m_doorOpenedFrame = 0;
				m_doors[i].m_doorWaitOpenFrame = now;

				// set the flags that will show the difference in the model
				m_clearFlags.set( theOpeningFlags[i], true );
				m_setFlags.set( theOpeningFlags[i], false );

				m_setFlags.set( theWaitingOpenFlags[i] );
				m_flagsDirty = TRUE;

			}

		}
		else if( m_doors[i].m_doorWaitOpenFrame )
		{

			if( now - m_doors[i].m_doorWaitOpenFrame > waitOpenTime && !m_doors[i].m_holdOpen )
			{

				// set our frame marker for closing
				m_doors[i].m_doorWaitOpenFrame = 0;
				m_doors[i].m_doorClosedFrame = now;

				// set the flags that show the difference in the art
				m_clearFlags.set( theWaitingOpenFlags[i], true );
				m_setFlags.set( theWaitingOpenFlags[i], false );

				m_setFlags.set( theClosingFlags[i] );
				m_flagsDirty = TRUE;

			}

		}
		else if( m_doors[i].m_doorClosedFrame && !m_doors[i].m_holdOpen )
		{

			if( now - m_doors[i].m_doorClosedFrame > closingTime )
			{

				// set our frame marker for the closed door frame
				m_doors[i].m_doorClosedFrame = 0;

				// set the flags that will show the difference in the model
				m_clearFlags.set( theClosingFlags[i], true );
				m_setFlags.set( theClosingFlags[i], false );
				m_flagsDirty = TRUE;

			}

		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, MC-1: R41A-6 / GD-2 / GD-4; 7BA770, E1 + E2) rules 4 and GGC_RA3_DEP_QUEUE_CANCEL_OLD not set: the first
    of the queue is asked again at every update (update) */
//-------------------------------------------------------------------------------------------------
static Bool ra3DepQueueCancelOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEP_QUEUE_CANCEL_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E83 11-29, UG-3) rules 4 and GGC_RA3_PROD_FLOATSUM_OLD not set: an upgrade's progress a float summed as the
	original's (update); units as before (UG-3b: an original replay to check first) */
//-------------------------------------------------------------------------------------------------
static Bool ra3UpgradeFloatSumOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_PROD_FLOATSUM_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E90 11-29, T42-1 / UG-3b) rules 4 and GGC_RA3_UNIT_FLOATSUM_OLD not set: a unit's progress a float summed
	and paid for as the upgrades' (update; units go through the same 7BA770 -> 6F4870 / 70F440 / 6F4D00, t42u E3) */
//-------------------------------------------------------------------------------------------------
static Bool ra3UnitFloatSumOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_UNIT_FLOATSUM_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E83 11-29, AM-9) rules 4 and GGC_RA3_ATTRMOD_PRODUCTION_OLD not set: the factory's PRODUCTION attribute
	modifier divides the total frames (update) */
//-------------------------------------------------------------------------------------------------
static Bool ra3AttrModProductionOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ATTRMOD_PRODUCTION_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E91 11-29, R42C-10 / R42C-20 / GD-2 / MC1-4; 7BA770's unit branch 7BA8B7..7BA9A0, E2) rules 4,
	GGC_RA3_DEP_QUEUE_CANCEL_OLD and GGC_RA3_DEP_QUEUE_TAIL_OLD not set: the queue asked again as the original's (update) */
//-------------------------------------------------------------------------------------------------
static Bool ra3DepQueueTailOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEP_QUEUE_TAIL_OLD");
	return ra3DepQueueCancelOn() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E91 11-29, R42C-10 / GD-5; 4E2C10 -> 4DEA60, E1: 4D7CC0 RequiredObject 3, 4D7C00 NeededUpgrade 2 / 6, then
	4DB800 / 4D7D70 / 4D7E00 / 4D7E80 1) the original's code for a unit's GameDependency asked with {player, factory, 0}: 0 met;
	3 an object it needs missing ("Object =" lines); 2 an upgrade it needs missing, or 6 one there (an object upgrade on the
	factory) whose tech source is broken (RA3TechUpgradeReceiver::ra3SourceBrokenFor; GGC_RA3_DEP_TECH_SOURCE_OLD=1: never),
	whichever comes first in its NeededUpgrade order; 1 the rest. Its Buildable is not looked at (7BA770's loop asks each
	entry's checker as it is) */
//-------------------------------------------------------------------------------------------------
static Int ra3UnitDepCode( const Player *player, const Object *factory, const ThingTemplate *unit )
{
	if( unit == nullptr )
		return 0;
	const Int n = unit->getPrereqCount();
	for( Int p = 0; p < n; ++p )
		if( unit->getNthPrereq( p )->ra3IsRequiredObject() && !unit->getNthPrereq( p )->isSatisfied( player ) )
			return 3;
	for( Int p = 0; p < n; ++p )
	{
		const Int code = unit->getNthPrereq( p )->ra3NeededUpgradeCode( player, factory );
		if( code != 0 )
			return code;
	}
	for( Int p = 0; p < n; ++p )
		if( !unit->getNthPrereq( p )->isSatisfied( player ) || !unit->getNthPrereq( p )->isSatisfiedByProducer( factory ) )
			return 1;
	return 0;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11; 6F4BA0, E1) a unit entry the one made this update passes over: its code 6 (an
	object upgrade it needs there on the factory but its tech source broken: EMP'd or paralysed, none other near; the Allied
	clearances). GGC_RA3_DEP_TECH_SOURCE_OLD=1: none */
//-------------------------------------------------------------------------------------------------
static Bool ra3Code6( const Player *player, const Object *factory, const ProductionEntry *e )
{
	if( !RA3TechUpgradeReceiver::ra3TechSourceOn() || e->getProductionType() != PRODUCTION_UNIT || !e->getProductionObject() )
		return FALSE;
	const ThingTemplate *unit = e->getProductionObject();
	Bool any6 = FALSE;
	for( Int p = 0; p < unit->getPrereqCount() && !any6; ++p )
		any6 = unit->getNthPrereq( p )->ra3NeededUpgradeCode( player, factory ) == 6;
	return any6 && ra3UnitDepCode( player, factory, unit ) == 6;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, MC-1 GD-2; 7BA770's unit branch, E2: the unit's template checker {player, factory, 0}, 4E2C10) what the
    unit needs (its Prerequisites: its GameDependency, and the object upgrades on the factory) not met now */
//-------------------------------------------------------------------------------------------------
static Bool ra3UnitDepFails( const Player *player, const Object *factory, const ThingTemplate *unit )
{
	if( unit == nullptr || unit->getBuildable() == BSTATUS_IGNORE_PREREQUISITES )
		return FALSE;
	// (rules 4, E91 11-29, GD-5) nor one of code 6 (its tech source broken: GGC_RA3_DEP_TECH_SOURCE_OLD=1, none is)
	if( RA3TechUpgradeReceiver::ra3TechSourceOn() && ra3UnitDepCode( player, factory, unit ) == 6 )
		return FALSE;
	for( Int p = 0; p < unit->getPrereqCount(); ++p )
	{
		const ProductionPrerequisite *pre = unit->getNthPrereq( p );
		if( !pre->isSatisfied( player ) || !pre->isSatisfiedByProducer( factory ) )
			return TRUE;
	}
	return FALSE;
}
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpdateSleepTime ProductionUpdate::update()
{
/// @todo srj use SLEEPY_UPDATE here
	ProductionEntry *production = m_productionQueue;
	const ProductionUpdateModuleData *d = getProductionUpdateModuleData();
	UnsignedInt now = TheGameLogic->getFrame();
	Object *us = getObject();

	// update the door behaviors
	if( d->m_numDoorAnimations > 0 )
		updateDoors();

	//
	// if we're in the construction complete state ... we need to check frame
	// we're in it and get out of it when the time is up
	//
	if( m_constructionCompleteFrame )
	{

		if( now - m_constructionCompleteFrame > d->m_constructionCompleteDuration )
		{

			// set our frame marker to be out of construction complete state
			m_constructionCompleteFrame = 0;

			// set the flags that show the difference in the model
			m_clearFlags.set( MODELCONDITION_CONSTRUCTION_COMPLETE, true );
			m_setFlags.set( MODELCONDITION_CONSTRUCTION_COMPLETE, false );
			m_flagsDirty = TRUE;

		}

	}

	// if we have dirty bits that need to be set and cleared, do it here all at once
	if( m_flagsDirty == TRUE )
	{
		Drawable *draw = us->getDrawable();

		if( draw )
			draw->clearAndSetModelConditionFlags( m_clearFlags, m_setFlags );

		// clear the things we just set and turn off our dirty flag
		m_clearFlags.clear();
		m_setFlags.clear();
		m_flagsDirty = FALSE;

	}

	// if nothing in the queue get outta here
	if( production == nullptr )
		return UPDATE_SLEEP_NONE;

	//
	// if we've become OBJECT_STATUS_SOLD, halt all production ... leave things in the
	// queue because if the sell process completes we get money back for them, for now we
	// will be just frozen in time
	// Actually, there will usually be nothing in the queue since everything gets cancel/refunded
	// at the start of sell, but we still don't want to do anything here.
	//
	if( us->getStatusBits().test( OBJECT_STATUS_SOLD ) )
		return UPDATE_SLEEP_NONE;

	// get the player that is building this thing
	Player *player = us->getControllingPlayer();

	// sanity
	if( player == nullptr )
	{

		// remove from queue list
		removeFromProductionQueue( production );

		// delete the production entry
		deleteInstance(production);

		return UPDATE_SLEEP_NONE;

	}

	//
	// you can disallow types of units on the fly in scripts, so if there is something
	// in the queue that suddenly can't be build then get rid of it
	//
	if( production->getProductionType() == PRODUCTION_UNIT &&
			player->allowedToBuild( production->getProductionObject() ) == FALSE )
	{

		// Don't cancel dozers in the queue.  jba.
		if (!production->getProductionObject()->isKindOf(KINDOF_DOZER))
		{
			if( cancelUnitCreate(production) )
				return UPDATE_SLEEP_NONE;
		}

	}

	// OpenCNC (rules 4, MC-1: R41A-6 / GD-2 / GD-4; 7BA770, E1 + E2) the first of the queue asked again: an object upgrade the
	// building may no longer research (779470: no module of it takes the upgrade, or its GameDependency fails now: a refinery
	// gone, the building unpacking) is cancelled (799250: its money back) and nothing more this update; a unit whose
	// prerequisites fail now (a tech building gone): the first unit of the queue whose prerequisites fail is cancelled (7993D0)
	// and nothing more this update. STAND-IN: 7993D0's refund as ours (cancelUnitCreate: what was paid), the skip tests 7DF770
	// and the entry's +0x4E / +0x65 (E0) not done, the code 6 that is not cancelled (GD-5) we have not got, the on-hold one asked
	// too (where 7BA770 asks its hold is not read). GGC_RA3_DEP_QUEUE_CANCEL_OLD=1: none of it
	// OpenCNC (rules 4, E91 11-29, R42C-10 / R42C-20 / GD-2 / MC1-4; 7BA770's unit branch 7BA8B7..7BA9A0, E2; its current entry
	// 6F4BA0, E1) asked again as the original's: only the entry made this update (the first not on hold, a unit not of code 6:
	// GD-5), not the head; nothing made (all on hold): nothing asked. That entry an object upgrade the building may no longer
	// research: cancelled (799250: its money back), nothing more this update (as before). That entry a unit whose Buildable
	// is YES (7DF770 = getBuildable, the scripts' override too: IGNORE_PREREQUISITES, NO and ONLY_BY_AI not asked) with a
	// GameDependency (its checker) not met: from the queue's tail back (+0x38, +0x58) the first unit whose code is neither 0
	// nor 6 is cancelled (7993D0: what was paid given back), one on hold too, and nothing more this update; one an update.
	// STAND-IN: the entry's +0x4E (IgnorePreReqs; the data has none) we have not got. GGC_RA3_DEP_QUEUE_TAIL_OLD=1: the head
	// asked, from the head on (below, as before)
	const Bool ra3Tail = ra3DepQueueTailOn();
	auto ra3Current = [&]() -> ProductionEntry *
	{
		ProductionEntry *e = m_productionQueue;
		const Bool byType = ProductionUpdate::ra3HoldByType();
		while( e != nullptr && ( ( byType && e->m_ra3OnHold ) || ra3Code6( player, us, e ) ) )
			e = e->m_next;
		return e;
	};
	if( ra3Tail )
	{
		production = ra3Current();
		if( production == nullptr || production->m_ra3OnHold )
			return UPDATE_SLEEP_NONE;
		const UpgradeTemplate *cur = production->m_type == PRODUCTION_UPGRADE ? production->m_upgradeToResearch : nullptr;
		if( cur && cur->getUpgradeType() == UPGRADE_TYPE_OBJECT && ( !us->affectedByUpgrade( cur ) || !cur->ra3Allows( us ) ) )
		{
			if( getenv( "GGC_RA3_DEP_LOG" ) )
				fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled\n", now, us->getTemplate()->getName().str(), (unsigned)us->getID(),
				          cur->getUpgradeName().str() );
			cancelUpgrade( production );
			return UPDATE_SLEEP_NONE;
		}
		const ThingTemplate *unit = production->m_type == PRODUCTION_UNIT ? production->m_objectToProduce : nullptr;
		if( unit && unit->getBuildable() == BSTATUS_YES && unit->getPrereqCount() > 0 && ra3UnitDepCode( player, us, unit ) != 0 )
			for( ProductionEntry *e = m_productionQueueTail; e; e = e->m_prev )
			{
				const Int code = e->m_type == PRODUCTION_UNIT ? ra3UnitDepCode( player, us, e->m_objectToProduce ) : 0;
				if( code != 0 && code != 6 )
				{
					if( getenv( "GGC_RA3_DEP_LOG" ) )
						fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled (code %d, from the tail)\n", now, us->getTemplate()->getName().str(),
						          (unsigned)us->getID(), e->m_objectToProduce->getName().str(), (int)code );
					cancelUnitCreate( e );
					return UPDATE_SLEEP_NONE;
				}
			}
	}
	if( !ra3Tail && ra3DepQueueCancelOn() )
	{
		const UpgradeTemplate *head = production->m_type == PRODUCTION_UPGRADE ? production->m_upgradeToResearch : nullptr;
		if( head && head->getUpgradeType() == UPGRADE_TYPE_OBJECT && ( !us->affectedByUpgrade( head ) || !head->ra3Allows( us ) ) )
		{
			if( getenv( "GGC_RA3_DEP_LOG" ) )
				fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled\n", now, us->getTemplate()->getName().str(), (unsigned)us->getID(),
				          head->getUpgradeName().str() );
			cancelUpgrade( production );
			return UPDATE_SLEEP_NONE;
		}
		if( production->m_type == PRODUCTION_UNIT && ra3UnitDepFails( player, us, production->m_objectToProduce ) )
			for( ProductionEntry *e = m_productionQueue; e; e = e->m_next )
				if( e->m_type == PRODUCTION_UNIT && ra3UnitDepFails( player, us, e->m_objectToProduce ) )
				{
					if( getenv( "GGC_RA3_DEP_LOG" ) )
						fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled\n", now, us->getTemplate()->getName().str(), (unsigned)us->getID(),
						          e->m_objectToProduce->getName().str() );
					cancelUnitCreate( e );
					return UPDATE_SLEEP_NONE;
				}
	}
	// OpenCNC (rules 4, E90 11-29, R42C-9b; 6F4BA0, E2: the first entry not on hold (+0x64) and not taken off (+0x65)) the
	// entry made this update is the first of the queue not on hold, not only its head: a unit type on hold is passed over and
	// what is behind it is made (the user's original test, E3: Hammer, Hammer, miner, the Hammers held: the miner made); set
	// going again, the head is made again and the one behind waits where it is (its money kept). STAND-IN: the asking again
	// above still asks the head (R42C-10 (1), part 2); the code 6 a unit's entry is passed over for (GD-5) we have not got.
	// GGC_RA3_PROD_HOLD_SKIP_OLD=1: the head on hold stops all, as before (below)
	// (rules 4, E91 11-29, GD-5; 6F4BA0, E1) a unit of code 6 passed over too (its tech source broken; GGC_RA3_DEP_TECH_SOURCE_OLD=1:
	// none is); chosen above when asked again as the original's (GGC_RA3_DEP_QUEUE_TAIL_OLD not set)
	if( !ra3Tail && ( ProductionUpdate::ra3HoldByType() || RA3TechUpgradeReceiver::ra3TechSourceOn() ) )
	{
		production = ra3Current();
		if( production == nullptr )
			return UPDATE_SLEEP_NONE;
	}
	// OpenCNC (Red Alert 3, R6.10 (3)): nothing made while the first of the queue is on hold
	if( production->m_ra3OnHold )
		return UPDATE_SLEEP_NONE;

	// how many total logic frames does it take to produce this unit
	Int totalProductionFrames;
	if( production->m_type == PRODUCTION_UNIT )
		totalProductionFrames = production->m_objectToProduce->calcTimeToBuild( player );
	else
		totalProductionFrames = production->m_upgradeToResearch->calcTimeToBuild( player );

	// OpenCNC (rules 4, E83 11-29, AM-9; 6F4C30, E1: 4DAA10(the pool, 13) found -> (int)(float)((float)frames / its value)) a
	// factory with a PRODUCTION attribute modifier (the Cryo beam's AttributeModifer_CryoBeam_02 .. _10: 0.8 .. 0.0001) takes
	// that much longer, a unit or an upgrade; the value: the pool's fold (4DAA10; E92 11-30, AM-1; GGC_RA3_ATTRMOD_FOLD_OLD=1: the
	// product, the STAND-IN before); never under
	// one frame (6F4870). GGC_RA3_ATTRMOD_PRODUCTION_OLD=1: none, as before
	if( ra3AttrModProductionOn() )
	{
		const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of( us );
		if( pool && pool->has( RA3AttributeModifierPool::PRODUCTION ) )
		{
			totalProductionFrames = (Int)( INT_TO_REAL( totalProductionFrames ) / pool->multiplier( RA3AttributeModifierPool::PRODUCTION ) );
			if( totalProductionFrames < 1 )
				totalProductionFrames = 1;
		}
	}

	// OpenCNC (rules 4, E83 11-29, UG-3 / UG-1; 7BA770 LABEL_44 -> 6F4870 / 70F440 / 6F4D00, E1 + E2: bridge20.c / .asm,
	// round 15's 70F440.asm) an upgrade as the original makes it: each update its step = 100 / the frames now (a float,
	// the frames asked again every update: low power, the modifier), next = min(100, progress + step); one paid for as it
	// is made (UG-1) first pays what next comes to: (int)(float)ceil((float)(price x next) x 0.01f) (the x87 at single
	// precision, r32 C), never more than the price, less what is paid; short of the money nothing this update (no step);
	// then progress = next, and (7BA770, E2: price 0 only) a second step for one with no price; done in the update its
	// progress reaches 100 (6F4D00; 70F5E0 false for upgrades): 150 frames -> 151, 225 -> 226, 450 -> 451. Units as before
	// (UG-3b). GGC_RA3_PROD_FLOATSUM_OLD=1: frames / total, as before
	// (rules 4, E90 11-29, T42-1 / T42-2 / UG-3b / UP-7; t42u, E3: two Soviet miners' 311 steps each f32(p + f32(100 / 300)), the
	// money paid at each min(price, ceil(f32(f32(price x p) x 0.01f))) at single precision (three steps tell it from the x87's
	// extended: 294 / 518 / 1092); the same 7BA770 -> 6F4870 -> 70F440 -> 6F4D00 as the upgrades', callers 7BAA99 / 7BAAFF /
	// 7BABE7) a unit too, unless GGC_RA3_UNIT_FLOATSUM_OLD=1: 150 frames -> 151 updates, 300 -> 300, 75 -> 75, 60 -> 61; one
	// paid for as it is made (ra3PaysAsBuilt) pays by the same formula, short of the money no step; with the door (T42-3) a 10 s
	// unit's cycle stays 161 (151 + 10). GGC_RA3_UNIT_FLOATSUM_OLD=1: frames / total and the pay below, as before
	const Bool ra3FloatSum = ( production->m_type == PRODUCTION_UPGRADE && ra3UpgradeFloatSumOn() ) ||
	                         ( production->m_type == PRODUCTION_UNIT && ra3UnitFloatSumOn() );
	if( ra3FloatSum )
	{
		const Real step = 100.0f / INT_TO_REAL( totalProductionFrames < 1 ? 1 : totalProductionFrames );
		Real next = production->m_percentComplete + step;
		if( next >= 100.0f )
			next = 100.0f;
		if( production->m_ra3PaysAsBuilt )
		{
			Real share = INT_TO_REAL( production->m_ra3Cost ) * next;
			share = share * 0.01f;
			Int due = (Int)(Real)ceil( (double)share );
			if( due > production->m_ra3Cost )
				due = production->m_ra3Cost;
			if( production->m_ra3Paid < due )
			{
				const Int pay = due - production->m_ra3Paid;
				Money *money = player->getMoney();
				if( money->countMoney() < (UnsignedInt)pay )
					return UPDATE_SLEEP_NONE;
				money->withdraw( pay, FALSE );
				production->m_ra3Paid += pay;
			}
		}
		production->m_percentComplete = next;
		production->m_framesUnderConstruction++;
		// (rules 4, E90 11-29, T42-9 / R42C-12; 7BABB3, E2: cmp [entry+30h], 0) the price noted in the entry when it was queued
		// (a unit: always, m_ra3Cost; an upgrade paid for as it is made, UG-1: its m_ra3Cost), not the price now. A unit never
		// comes here under GGC_RA3_UNIT_FLOATSUM_OLD=1; an upgrade's then (or not paid as made) asked now, as before
		const Bool notedPrice = production->m_type == PRODUCTION_UNIT || ( ra3UnitFloatSumOn() && production->m_ra3PaysAsBuilt );
		if( ( notedPrice ? production->m_ra3Cost : production->m_upgradeToResearch->calcCostToBuild( player ) ) == 0 )
			production->m_percentComplete += step;
	}

	// OpenCNC (Red Alert 3, IDA round 15, 15.6.5: 70F440): a unit paid for as it is made pays, for each step, what its
	// progress then comes to (the price times the progress, rounded up, never more than the price) less what is paid;
	// short of that, the step is not made (nothing is paid in part: it waits)
	// (rules 4, E83 11-29, UG-1) an upgrade paid for as it is made (ra3UpgradePaysAsBuilt) without the float progress
	// (GGC_RA3_PROD_FLOATSUM_OLD=1) pays here as the units do; m_ra3PaysAsBuilt is only set on an upgrade by UG-1 (=1: as before)
	if( !ra3FloatSum && production->m_ra3PaysAsBuilt && production->m_ra3Paid < production->m_ra3Cost )
	{
		Real next = totalProductionFrames > 0
			? INT_TO_REAL( production->m_framesUnderConstruction + 1 ) / INT_TO_REAL( totalProductionFrames ) * 100.0f : 100.0f;
		if( next > 100.0f )
			next = 100.0f;
		Int due = (Int)ceilf( INT_TO_REAL( production->m_ra3Cost ) * next / 100.0f );
		if( due > production->m_ra3Cost )
			due = production->m_ra3Cost;
		const Int step = due - production->m_ra3Paid;
		if( step > 0 )
		{
			Money *money = player->getMoney();
			if( money->countMoney() < (UnsignedInt)step )
				return UPDATE_SLEEP_NONE;
			money->withdraw( step, FALSE );
			production->m_ra3Paid += step;
		}
	}

	// increase the frames we've been under production for
	// (rules 4, E83 11-29, UG-3: the float path above has done both)
	if( !ra3FloatSum )
	{
		production->m_framesUnderConstruction++;

		// figure out our percent complete
		production->m_percentComplete = INT_TO_REAL( production->m_framesUnderConstruction ) /
		                                INT_TO_REAL( totalProductionFrames ) *
		                                100.0f;
	}

	// if we've reached 100% or more we're done, tada!
	if( production->m_percentComplete >= 100.0f )
	{

		// handle unit production items
		if( production->m_type == PRODUCTION_UNIT )
		{
			Object *creationBuilding = us;

			// create this unit

			//if I've got a ExitModule
			ExitInterface *exitInterface = creationBuilding->getObjectExitInterface();
			if( exitInterface )
			{

				//
				// only exit if the exit interface will let us ... if we can't we'll just keep this
				// unit in the production and keep "overbuilding" it, every frame we will check to see
				// if we can exit and then move onto production of the next one
				//
				Int numberToTry = production->getProductionQuantityRemaining();// this will change midloop, so it can't be the For clause
				for( int i = 0; i < numberToTry; i++ )
				{
					ExitDoorType exitDoor = production->getExitDoor();
					if (exitDoor == DOOR_NONE_AVAILABLE)
					{
						exitDoor = exitInterface->reserveDoorForExit(production->m_objectToProduce, nullptr);
						production->setExitDoor(exitDoor);
					}

					if (exitDoor != DOOR_NONE_AVAILABLE)
					{
						// note, could be DOOR_NONE_NEEDED! so door could be null. (srj)
						DoorInfo* door = (exitDoor >= 0 && exitDoor < DOOR_COUNT_MAX) ? &m_doors[exitDoor] : nullptr;

						//
						// if the producing structure has a door opening animation we will set the condition
						// bits to open the door (note that we must also take care to remove any condition
						// that had us previously closing a door)
						//
						const ProductionUpdateModuleData *d = getProductionUpdateModuleData();
						if( d->m_numDoorAnimations > 0 && door != nullptr )
						{

							// if the door is closed, open it
							if( door->m_doorOpenedFrame == 0 && door->m_doorWaitOpenFrame == 0 && door->m_doorClosedFrame == 0 )
							{

								door->m_doorOpenedFrame = now;
								m_setFlags.set( theOpeningFlags[exitDoor] );
								m_flagsDirty = TRUE;

							}
							// if the door is waiting-open, keep it there
							else if( door->m_doorWaitOpenFrame != 0 )
							{

								door->m_doorWaitOpenFrame = now;

							}
							// if the door is closing, for now, pop it to waiting open
							else if( door->m_doorClosedFrame != 0 )
							{

								door->m_doorWaitOpenFrame = now;

								m_clearFlags.set( theOpeningFlags[exitDoor], true );
								m_clearFlags.set( theClosingFlags[exitDoor], true );
								m_setFlags.set( theOpeningFlags[exitDoor], false );
								m_setFlags.set( theClosingFlags[exitDoor], false );

								m_setFlags.set( theWaitingOpenFlags[exitDoor] );
								m_flagsDirty = TRUE;

							}

						}

						// we now go into the construction complete condition for a while
						if( m_constructionCompleteFrame == 0 )
						{

							m_constructionCompleteFrame = now;
							m_setFlags.set( MODELCONDITION_CONSTRUCTION_COMPLETE );
							m_flagsDirty = TRUE;

						}

						//
						// make a new object, note that for production buildings that have door
						// animations we will not make the object until the door has been totally
						// opened
						//
						if( d->m_numDoorAnimations == 0 || door == nullptr || door->m_doorWaitOpenFrame != 0 )
						{
							Object *newObj = TheThingFactory->newObject( production->m_objectToProduce,
																	creationBuilding->getControllingPlayer()->getDefaultTeam() );

							newObj->setProducer(creationBuilding);
							if (Object::ra3PurchasePriceOn())
							{
								const Int paidPrice = production->m_ra3Cost > 0
									? production->m_ra3Cost
									: production->m_objectToProduce->calcCostToBuild(creationBuilding->getControllingPlayer());
								newObj->setRA3PurchasePrice((Real)paidPrice);
							}
							if (ra3SpawnProduceFadeOn() && d->m_ra3NewObjectFadeInFrames > 0)
							{
								if (Drawable *dr = newObj->getDrawable())
									dr->fadeIn(d->m_ra3NewObjectFadeInFrames);
							}

							// OpenCNC (rules 4, E148 12-04, GOA-1: 7BA770 7BB3B4..7BB3F9 E2; R44A-13 t35d / t44m, R45B-7 test25-g E3) a new
							// unit with a JustBuiltTime has MC JUST_BUILT and is HELD n = trunc(JustBuiltTime x 15) frames (single precision: the ore
							// collectors 45, the King Oni 22), before its exit's command as the original (idle -> MC 266 -> HELD ->
							// MC 152 -> cmd 10). It still moves out: a timed HELD does not stop moving (Object::isMobile,
							// AIUpdateInterface::isDoingGroundMovement with MC JUST_BUILT: the release list, STAND-IN).
							// COMING_OUT_OF_FACTORY (152, the draw's) not set: we have none. GGC_RA3_JUSTBUILT_HELD_OLD=1: none
							// (E255 12-13, the fourth cycle's no. 5: EXIT_HELD_CLEAR; R51-88, r51_result_C-cont, R51C-88-2, E2 + E3: 7BB3F4 sets it,
							// 7BB613 calls the exit interface straight after, whose 7B6A00 clears it at 7B6FF7 before the exit path's command: the
							// original's HELD lasts no frame, only MC 266 JUST_BUILT its n) cleared by the exit below (QueueProductionExitUpdate::
							// exitObjectViaDoor) in this frame; the release list then meets none. GGC_RA3_EXIT_HELD_CLEAR_OLD=1: n frames, as before
							if( ra3JustBuiltHeldOn() )
							{
								const Int held = (Int)( newObj->getTemplate()->getRA3JustBuiltTime() * 15.0f );
								if( held > 0 )
								{
									RA3WeaponStatuses::setTimedCondition( newObj, MODELCONDITION_JUST_BUILT, now + held );
									newObj->setDisabledUntil( DISABLED_HELD, now + held );
								}
							}
							// OpenCNC (rules 4, E151 12-05, XP-2; 7BA770, E1) the factory's experience for the unit it made: its BuildCost (no
							// player's discount: 7DF7E0(template, 0); the template's own value, friend_getBuildCost); none with GiveNoXP
							// (GGC_RA3_VET_PRODUCE_XP_OLD=1: none, as before)
							ra3GiveProduceXP( d, creationBuilding, production->m_objectToProduce->friend_getBuildCost() );

							// call the exit interface to do the rally point and position stuff
							exitInterface->exitObjectViaDoor( newObj, exitDoor );

							// OpenCNC (Red Alert 3, R6.3): the factory's stance goes to what it makes (if the unit may have it)
							if( const RA3StancesBehavior *factoryStance = RA3StancesBehavior::of( creationBuilding ) )
								if( RA3StancesBehavior *unitStance = RA3StancesBehavior::of( newObj ) )
									unitStance->setStance( factoryStance->currentStance() );

							// OpenCNC (Red Alert 3, R6.5): the veteran factory -- its upgrades give what it makes theirs
							// (GiveUpgradeToProduced: Upgrade_ProductionVeterancy_VETERAN -> Upgrade_CreationVeterancy_VETERAN)
							for( const std::pair<AsciiString, AsciiString> &give : d->m_ra3GiveUpgrades )
							{
								const UpgradeTemplate *required = TheUpgradeCenter->findUpgrade( give.first );
								const UpgradeTemplate *provided = TheUpgradeCenter->findUpgrade( give.second );
								if( !required || !provided )
									continue;
								const Bool has = required->getUpgradeType() == UPGRADE_TYPE_PLAYER ?
									creationBuilding->getControllingPlayer()->hasUpgradeComplete( required ) : creationBuilding->hasUpgrade( required );
								if( has && !newObj->hasUpgrade( provided ) )
									newObj->giveUpgrade( provided );
							}

							// since we successfully exited via this door, we should NOT call unreserveDoorForExit
							// when we toss this production entry. so set it back to an innocuous value.
							production->setExitDoor(DOOR_NONE_AVAILABLE);

							// Now, play the sound associated with the new object's production.
							AudioEventRTS voiceCreate = *newObj->getTemplate()->getVoiceCreated();
							voiceCreate.setObjectID(newObj->getID());
							TheAudio->addAudioEvent(&voiceCreate);

							// call the onUnitCreated for the player
							creationBuilding->getControllingPlayer()->onUnitCreated( creationBuilding, newObj );

							// onCreates have been called on newObj, and after that the owner was set,
							// so now is the time to call the game side of CreateModules
							for (BehaviorModule** m = newObj->getBehaviorModules(); *m; ++m)
							{
								CreateModuleInterface* create = (*m)->getCreate();
								if (!create)
									continue;
								create->onBuildComplete();
							}

							if( production->getProductionQuantity() == production->getProductionQuantityRemaining() )
							{
								//Call the voice created for the 1st object -- because it's possible to create multiple objects like redguards!
								AudioEventRTS sound = *newObj->getTemplate()->getPerUnitSound( "VoiceCreate" );
								sound.setObjectID( newObj->getID() );
								TheAudio->addAudioEvent( &sound );
							}

							creationBuilding->getControllingPlayer()->getAcademyStats()->recordProduction( newObj, creationBuilding );

							//We created one guy, but we may want to do more so we should stay in this node of production.
							// This is last so the voice check can easily check for "first" guy
							production->oneProductionSuccessful();

						}

					}

				}

				if( production->getProductionQuantityRemaining() == 0 )
				{
					// remove this production entry so we can go on to the next if we are totally finished
					removeFromProductionQueue( production );

					// delete the production entry
					deleteInstance(production);
				}

			}
			else
			{

				// there is no exit interface, this is an error
				DEBUG_CRASH( ("Cannot create '%s', there is no ExitUpdate interface defined for producer object '%s'",
															production->m_objectToProduce->getName().str(),
															creationBuilding->getTemplate()->getName().str()) );

				// remove this item from the production queue
				removeFromProductionQueue( production );

				// delete the production entry
				deleteInstance(production);

			}

		}
		else if( production->m_type == PRODUCTION_UPGRADE )
		{
			const UpgradeTemplate *upgrade = production->m_upgradeToResearch;

			// OpenCNC (rules 4, E151 12-05, XP-2; 7BA770, E1: 547140(upgrade, no player) = its cost) the factory's experience for the
			// upgrade, before it is given; none with GiveNoXP (GGC_RA3_VET_PRODUCE_XP_OLD=1: none, as before)
			ra3GiveProduceXP( d, us, upgrade->calcCostToBuild( nullptr ) );

			// we finished an upgrade, lets add that money spent on it to the scorekeeper
			player->getScoreKeeper()->addMoneySpent(upgrade->calcCostToBuild(player));

			// notify the script engine
			TheScriptEngine->notifyOfCompletedUpgrade(
				us->getControllingPlayer()->getPlayerIndex(),
				upgrade->getUpgradeName(),
				us->getID());

			const char *evaOld = GGC_LOGIC_ENV("GGC_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
			const Bool ra3EvaCompleteAlways = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
				!(evaOld != nullptr && evaOld[0] == '1');
			// print a message to the local player, if it wants one
			if( us->isLocallyViewed() && (!upgrade->getDisplayNameLabel().isEmpty() || ra3EvaCompleteAlways) )
			{
				if( !upgrade->getDisplayNameLabel().isEmpty() )
				{
					UnicodeString msg;
					UnicodeString format = TheGameText->fetch( "UPGRADE:UpgradeComplete" );
					UnicodeString upgradeName = TheGameText->fetch( upgrade->getDisplayNameLabel().str() );

					msg.format( format.str(), upgradeName.str() );
					TheInGameUI->message( msg );
				}

				// upgrades are a more rare event, play a nifty radar event thingy
				TheRadar->createEvent( us->getPosition(), RADAR_EVENT_UPGRADE );

				//Play the sound for the upgrade, because we just built it!
				AudioEventRTS sound = *upgrade->getResearchCompleteSound();
				if( TheAudio->isValidAudioEvent( &sound ) )
				{
					//We have a custom upgrade complete sound.
					sound.setObjectID( us->getID() );
					TheAudio->addAudioEvent( &sound );
				}
				else
				{
					//Use a generic EVA event.
					TheEva->setShouldPlay(EVA_UpgradeComplete);
				}

				//Play any available unit specific sound for upgrade.
				sound = *upgrade->getUnitSpecificSound();
				sound.setObjectID( us->getID() );
				TheAudio->addAudioEvent( &sound );

			}

			// update the upgrade status in the player or give the upgrade to the object
			if( upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER )
			{
				player->addUpgrade( upgrade, UPGRADE_STATUS_COMPLETE );
			}
			else
			{
				us->giveUpgrade( upgrade );
			}

			player->getAcademyStats()->recordUpgrade( upgrade, FALSE );

			//Also mark the UI dirty -- incase object with upgrade cameo is selected.
			Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
			Object *selectedObject = draw ? draw->getObject() : nullptr;
			if( selectedObject )
			{
				const ThingTemplate *thing = selectedObject->getTemplate();
				for( Int i = 0; i < MAX_UPGRADE_CAMEO_UPGRADES; i++ )
				{
					AsciiString upgradeName = thing->getUpgradeCameoName( i );
					const UpgradeTemplate *testUpgrade = TheUpgradeCenter->findUpgrade( upgradeName );
					if( testUpgrade == upgrade )
					{
						//Our selected object has the upgrade
						TheControlBar->markUIDirty();
						break;
					}
				}
			}

			// remove this production entry so we can go on to the next
			removeFromProductionQueue( production );

			// delete the production entry
			deleteInstance(production);

		}

	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** Add the production entry to the *END* of the production queue list */
//-------------------------------------------------------------------------------------------------
void ProductionUpdate::addToProductionQueue( ProductionEntry *production )
{

	// check for empty list
	if( m_productionQueue == nullptr )
		m_productionQueue = production;

	// make any existing tail pointer now point to us, and we point back to them
	if( m_productionQueueTail )
	{

		m_productionQueueTail->m_next = production;
		production->m_prev = m_productionQueueTail;

	}

	// this production entry is now the new tail at the end of the list
	m_productionQueueTail = production;

	// we now have one more production item
	++m_productionCount;

	// when something is in the queue ... we are in the actively constructing state
	Drawable *draw = getObject()->getDrawable();
	if( draw )
	{
		ModelConditionFlags condition = draw->getModelConditionFlags();

		if( condition.test( MODELCONDITION_ACTIVELY_CONSTRUCTING ) == FALSE )
		{

			m_setFlags.set( MODELCONDITION_ACTIVELY_CONSTRUCTING );
			m_flagsDirty = TRUE;

		}

	}

}

//-------------------------------------------------------------------------------------------------
/** Remove the production entry from the production queue list */
//-------------------------------------------------------------------------------------------------
void ProductionUpdate::removeFromProductionQueue( ProductionEntry *production )
{
	if (production->m_type == PRODUCTION_UNIT &&
			production->m_exitDoor != DOOR_NONE_AVAILABLE)
	{
		ExitInterface* exitInterface = getObject()->getObjectExitInterface();
		if (exitInterface)
		{
			exitInterface->unreserveDoorForExit(production->m_exitDoor);
		}
	}

	// detach prev pointer, keep head pointer to the whole queue in tact
	if( production->m_prev )
		production->m_prev->m_next = production->m_next;
	else
		m_productionQueue = production->m_next;

	// detach next pointer, keep tail pointer to the whole queue in tact
	if( production->m_next )
		production->m_next->m_prev = production->m_prev;
	else
		m_productionQueueTail = production->m_prev;

	// we now have one less production item
	--m_productionCount;

	// when we go back to zero things in our queue, we clear the constructing state
	Drawable *draw = getObject()->getDrawable();
	if( draw )
	{
		ModelConditionFlags condition = draw->getModelConditionFlags();

		if( m_productionCount == 0 && condition.test( MODELCONDITION_ACTIVELY_CONSTRUCTING ) == TRUE )
		{

			m_clearFlags.set( MODELCONDITION_ACTIVELY_CONSTRUCTING, true );
			m_setFlags.set( MODELCONDITION_ACTIVELY_CONSTRUCTING, false );
			m_flagsDirty = TRUE;

		}

	}

/*
	// Debugging
	UnicodeString msg;
	if( production->getProductionType() == ProductionEntry::PRODUCTION_UNIT )
	{
		msg.format( L"Removed unit '%S'(%d)", production->getProductionObject()->getName().str(),
																					production->getProductionID() );
		TheInGameUI->message( msg );
	}
	else
	{
		msg.format( L"Remove upgrade '%S'", production->getProductionUpgrade()->getName().str() );
		TheInGameUI->message( msg );
	}
*/

}

//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::cancelUpgrade( ProductionEntry *production )
{
	DEBUG_ASSERTCRASH(production->getProductionType() == PRODUCTION_UPGRADE,
		("ProductionUpdate::cancelUpgrade - called with wrong production type"));

	Player *player = getObject()->getControllingPlayer();
	const UpgradeTemplate *upgrade = production->getProductionUpgrade();

	// sanity, you can't cancel it if the player isn't actually building one
	if( upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER && player->hasUpgradeInProduction( upgrade ) == FALSE )
		return FALSE;

	// refund money back to the player
	Money *money = player->getMoney();
	// OpenCNC (rules 4, E83 11-29, UG-1; 799250, E1: the entry's +104) one paid for as it is made: what was paid; else (and
	// GGC_RA3_UPGRADE_PAY_OLD=1) all of it, as before
	if( production->m_ra3PaysAsBuilt )
	{
		if( production->m_ra3Paid > 0 )
			money->deposit( production->m_ra3Paid, TRUE, FALSE );
	}
	else
		money->deposit( production->m_upgradeToResearch->calcCostToBuild( player ), TRUE, FALSE );

	if( TheGlobalData && TheGlobalData->m_ra3Only && TheEva && !getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		TheEva->playRA3Upgrade( upgrade, "buildCancelled", player );

	// remove this production from the queue
	removeFromProductionQueue( production );

	// delete production instance
	deleteInstance(production);

	//
	// remove the IN_PRODUCTION status of this upgrade from the player, object upgrades don't
	// have any other IN_PRODUCTION status other than their existence in the build queue
	//
	if( upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER )
		player->removeUpgrade( upgrade );

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::cancelUnitCreate( ProductionEntry *production )
{
	DEBUG_ASSERTCRASH(production->getProductionType() == PRODUCTION_UNIT,
		("ProductionUpdate::cancelUnitCreate - called with wrong production type"));

	Player *player = getObject()->getControllingPlayer();

#if !RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @bugfix arcticdolphin 07/09/2026 No cancel once the batch has started producing.
	if( production->getProductionQuantityRemaining() < production->getProductionQuantity() )
		return FALSE;
#endif

	// give the player the cost of the object back
	// OpenCNC (Red Alert 3, IDA round 15, 15.6.5: 7993D0): what was paid for one paid for as it is made
	Money *money = player->getMoney();
	if( production->m_ra3PaysAsBuilt )
	{
		if( production->m_ra3Paid > 0 )
			money->deposit( production->m_ra3Paid, TRUE, FALSE );
	}
	else
		money->deposit( production->m_objectToProduce->calcCostToBuild( player ), TRUE, FALSE );

	// OpenCNC (Red Alert 3, R6.9 (3)): the announcer: cancelled
	if( TheGlobalData->m_ra3Only && TheEva && !getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		TheEva->playRA3Of( production->m_objectToProduce, "buildCancelled", player );

	// remove from queue list
	removeFromProductionQueue( production );

	// delete the production entry
	deleteInstance(production);

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Is the upgrade already in the production queue.  Note that you can only have one
	* production entry for any given upgrade in the queue */
//-------------------------------------------------------------------------------------------------
Bool ProductionUpdate::isUpgradeInQueue( const UpgradeTemplate *upgrade ) const
{
	const ProductionEntry *production;

	for( production = firstProduction(); production; production = nextProduction( production ) )
		if( production->getProductionType() == PRODUCTION_UPGRADE &&
				production->getProductionUpgrade() == upgrade )
			return TRUE;

	return FALSE;  // not in queue

}

// ------------------------------------------------------------------------------------------------
/** count number of units with matching unit type in the production queue */
// ------------------------------------------------------------------------------------------------
UnsignedInt ProductionUpdate::countUnitTypeInQueue( const ThingTemplate *unitType ) const
{
	UnsignedInt count = 0;
	const ProductionEntry *production;

	for( production = firstProduction(); production; production = nextProduction( production ) )
		if( production->getProductionType() == PRODUCTION_UNIT &&
				production->getProductionObject() == unitType )
			count++;

	return count;

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ProductionUpdate::onDie( const DamageInfo *damageInfo )
{
	// we need to cancel all of our production on death
	cancelAndRefundAllProduction();
}

// ------------------------------------------------------------------------------------------------
/** Cancel each of the production items in the queue.  By going through the actual cancel
	* methods, the cost of each of those items will be refunded to the player */
// ------------------------------------------------------------------------------------------------
void ProductionUpdate::cancelAndRefundAllProduction()
{
	// Empirically, in release the code can loop forever.  So we limit to 100 passes. jba. [8/31/2003]
	const Int productionLimit = 100;// With luck, we never queue up 100 units. [8/31/2003]
	Int i;
	for(i = 0; i < productionLimit && m_productionQueue; ++i)
	{
		ProductionEntry *production = m_productionQueue;

		if( production->getProductionType() == PRODUCTION_UNIT )
		{
			if( !cancelUnitCreate( production ) )
			{
#if RETAIL_COMPATIBLE_CRC
				DEBUG_CRASH(("This code path cannot be reached"));
#endif
				// Unable to cancel for a refund... delete anyway.
				removeFromProductionQueue( production );
				deleteInstance( production );
			}
		}
		else if( production->getProductionType() == PRODUCTION_UPGRADE )
		{
			if( !cancelUpgrade( production ) )
			{
#if RETAIL_COMPATIBLE_CRC
				// Cannot cancel the head production... this loop is stuck now and can quit.
				return;
#else
				// Unable to cancel for a refund... delete anyway.
				removeFromProductionQueue( production );
				deleteInstance( production );
#endif
			}
		}
		else
		{
			// unknown production type
			DEBUG_CRASH(( "ProductionUpdate::cancelAndRefundAllProduction - Unknown production type '%d'", production->getProductionType() ));
			return;
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.10 (3)): the first of that unit or upgrade on hold, or not (ProductionUpdate.h) */
// ------------------------------------------------------------------------------------------------
const char *ProductionUpdate::ra3Hold( const ThingTemplate *unitType, const UpgradeTemplate *upgrade, Bool onHold )
{
	// OpenCNC (rules 4, E90 11-29, R42C-9b, r42 C six-4b; E2: 6DA800 / 6F4B10 / 6DA780 / 757C10 / 757AD0; E3: the user's original
	// test) a unit by its type: on hold, every entry of that unit (isEquivalentTo, as 7E43F0) not on hold and not done (under
	// 100) goes on hold (6DA800 -> 6F4B10 each); none newly held (all of them on hold, or none queued): the right click takes
	// the last of them off the queue, from the tail (6DA780 -> 7993D0: what was paid back; one on hold too). Going on: every
	// entry of it on hold goes on (757AD0; a click on its button then queues none more: RA3Commands, the scenario's produce).
	// The announcer once for the click (STAND-IN: 6F4B10 asks it for each entry; the original EVA's repeat rule E0). Upgrades
	// by their entry, as before (6F49F0 / 6F4A60). GGC_RA3_PROD_HOLD_SKIP_OLD=1: the first of that unit only, as before
	if( unitType && ra3HoldByType() )
	{
		Int changed = 0;
		Int found = 0;
		for( ProductionEntry *production = m_productionQueue; production; production = production->m_next )
		{
			if( production->m_type != PRODUCTION_UNIT || !production->m_objectToProduce->isEquivalentTo( unitType ) )
				continue;
			++found;
			if( onHold ? ( production->m_ra3OnHold || production->m_percentComplete >= 100.0f ) : !production->m_ra3OnHold )
				continue;
			production->m_ra3OnHold = onHold;
			if( onHold && changed == 0 && TheEva )
				TheEva->playRA3Of( production->m_objectToProduce, "buildOnHold", getObject()->getControllingPlayer() );
			++changed;
		}
		if( changed > 0 )
			return nullptr;
		if( !onHold )
			return found > 0 ? "not on hold" : "not making it";
		for( ProductionEntry *production = m_productionQueueTail; production; production = production->m_prev )
			if( production->m_type == PRODUCTION_UNIT && production->m_objectToProduce->isEquivalentTo( unitType ) )
				return cancelUnitCreate( production ) ? nullptr : "it cannot be taken off";
		return "not making it";
	}
	for( ProductionEntry *production = m_productionQueue; production; production = production->m_next )
	{
		const Bool match = unitType ?
			production->m_type == PRODUCTION_UNIT && production->m_objectToProduce->isEquivalentTo( unitType ) :
			upgrade && production->m_type == PRODUCTION_UPGRADE && production->m_upgradeToResearch == upgrade;
		if( !match )
			continue;
		if( production->m_ra3OnHold == onHold )
			return onHold ? "on hold already" : "not on hold";
		production->m_ra3OnHold = onHold;
		// the announcer: on hold (the unit's EvaEventArray, or the upgrade's LocalPlayerBuildOnHoldEvaEvent: 0x006F49F0)
		if( onHold && TheEva && production->m_type == PRODUCTION_UNIT )
			TheEva->playRA3Of( production->m_objectToProduce, "buildOnHold", getObject()->getControllingPlayer() );
		else if( onHold && TheEva && production->m_type == PRODUCTION_UPGRADE )
			TheEva->playRA3Upgrade( production->m_upgradeToResearch, "buildOnHold", getObject()->getControllingPlayer() );
		return nullptr;
	}
	return "not making it";
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ProductionUpdate::setHoldDoorOpen(ExitDoorType exitDoor, Bool holdIt)
{
	if (exitDoor >= DOOR_1 && exitDoor < DOOR_COUNT_MAX)
	{
		DoorInfo& door = m_doors[exitDoor];
		door.m_holdOpen = holdIt;
		if (holdIt && door.m_doorOpenedFrame == 0 && door.m_doorWaitOpenFrame == 0 && door.m_doorClosedFrame == 0)
		{
			door.m_doorOpenedFrame = TheGameLogic->getFrame();
			m_setFlags.set( theOpeningFlags[exitDoor] );
			m_flagsDirty = TRUE;
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Helper method to retrieve a production update interface from an object if one is present */
// ------------------------------------------------------------------------------------------------
/*static*/ ProductionUpdateInterface *ProductionUpdate::getProductionUpdateInterfaceFromObject( Object *obj )
{

	// sanity
	if( obj == nullptr )
		return nullptr;

	BehaviorModule **bmi;
	ProductionUpdateInterface *pui = nullptr;
	for( bmi = obj->getBehaviorModules(); *bmi; ++bmi )
	{

		pui = (*bmi)->getProductionUpdateInterface();
		if( pui )
			return pui;

	}

	// interface not found
	return nullptr;


}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void ProductionUpdate::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: OpenCNC (Red Alert 3 mode only, R6.10 (3)): whether each is on hold
	* 3: OpenCNC (Red Alert 3 mode only, IDA round 15): paid for as it is made, its price, what is paid */
// ------------------------------------------------------------------------------------------------
void ProductionUpdate::xfer( Xfer *xfer )
{

	// version (OpenCNC (Red Alert 3, R6.10 (3)): 2 in Red Alert 3 mode, whether each is on hold)
	XferVersion currentVersion = TheGlobalData->m_ra3Only ? 3 : 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// production queue count
	ProductionEntry *production;
	UnsignedShort productionCount = 0;
	for( production = m_productionQueue; production; production = production->m_next )
		productionCount++;
	xfer->xferUnsignedShort( &productionCount );

	// production queue data
	if( xfer->getXferMode() == XFER_SAVE )
	{
		AsciiString name;

		// write all queue data
		for( production = m_productionQueue; production; production = production->m_next )
		{

			// type
			xfer->xferUser( &production->m_type, sizeof( ProductionType ) );

			// thing/upgrade template name
			if( production->m_type == PRODUCTION_UNIT )
				name = production->m_objectToProduce->getName();
			else
				name = production->m_upgradeToResearch->getUpgradeName();
			xfer->xferAsciiString( &name );

			// production ID
			xfer->xferUser( &production->m_productionID, sizeof( ProductionID ) );

			// percent complete
			xfer->xferReal( &production->m_percentComplete );

			// frames under construction
			xfer->xferInt( &production->m_framesUnderConstruction );

			// production quantity
			xfer->xferInt( &production->m_productionQuantityTotal );

			// production quantity in progress
			xfer->xferInt( &production->m_productionQuantityProduced );

			// exit door
			xfer->xferInt( (Int*)&production->m_exitDoor );

			// (OpenCNC (Red Alert 3, R6.10 (3)): on hold)
			if( version >= 2 )
				xfer->xferBool( &production->m_ra3OnHold );

			// (OpenCNC (Red Alert 3, IDA round 15)): paid for as it is made; before: all paid when queued)
			if( version >= 3 )
			{
				xfer->xferBool( &production->m_ra3PaysAsBuilt );
				xfer->xferInt( &production->m_ra3Cost );
				xfer->xferInt( &production->m_ra3Paid );
			}

		}

	}
	else
	{
		AsciiString name;

		// the queue should be empty now
		if( m_productionQueue != nullptr )
		{

			DEBUG_CRASH(( "ProductionUpdate::xfer - m_productionQueue is not empty, but should be" ));
			throw SC_INVALID_DATA;

		}

		// read each element
		for( UnsignedShort i = 0; i < productionCount; ++i )
		{

			// allocate new production entry
			production = newInstance(ProductionEntry);

			// tie to list at end
			if( m_productionQueue == nullptr )
				m_productionQueue = production;

			// make any existing tail pointer now point to us, and we point back to them
			if( m_productionQueueTail )
			{

				m_productionQueueTail->m_next = production;
				production->m_prev = m_productionQueueTail;

			}

			// this production entry is now the new tail at the end of the list
			m_productionQueueTail = production;

			// type
			xfer->xferUser( &production->m_type, sizeof( ProductionType ) );

			// thing/upgrade template name
			xfer->xferAsciiString( &name );
			if( production->m_type == PRODUCTION_UNIT )
			{

				production->m_objectToProduce = TheThingFactory->findTemplate( name );
				if( production->m_objectToProduce == nullptr )
				{

					DEBUG_CRASH(( "ProductionUpdate::xfer - Cannot find template '%s'", name.str() ));
					throw SC_INVALID_DATA;

				}

			}
			else
			{

				production->m_upgradeToResearch = TheUpgradeCenter->findUpgrade( name );
				if( production->m_upgradeToResearch == nullptr )
				{

					DEBUG_CRASH(( "ProductionUpdate::xfer - Cannot find upgrade '%s'", name.str() ));
					throw SC_INVALID_DATA;

				}

			}

			// production ID
			xfer->xferUser( &production->m_productionID, sizeof( ProductionID ) );

			// percent complete
			xfer->xferReal( &production->m_percentComplete );

			// frames under construction
			xfer->xferInt( &production->m_framesUnderConstruction );

			// production quantity
			xfer->xferInt( &production->m_productionQuantityTotal );

			// production quantity in progress
			xfer->xferInt( &production->m_productionQuantityProduced );

			// exit door
			xfer->xferInt( (Int*)&production->m_exitDoor );

			// (OpenCNC (Red Alert 3, R6.10 (3)): on hold)
			if( version >= 2 )
				xfer->xferBool( &production->m_ra3OnHold );

			// (OpenCNC (Red Alert 3, IDA round 15)): paid for as it is made; before: all paid when queued)
			if( version >= 3 )
			{
				xfer->xferBool( &production->m_ra3PaysAsBuilt );
				xfer->xferInt( &production->m_ra3Cost );
				xfer->xferInt( &production->m_ra3Paid );
			}

		}

	}

	// unique id
	xfer->xferUser( &m_uniqueID, sizeof( ProductionID ) );

	// production count
	xfer->xferUnsignedInt( &m_productionCount );

	// construction complete frame
	xfer->xferUnsignedInt( &m_constructionCompleteFrame );

	// door info
	xfer->xferUser( &m_doors, sizeof( DoorInfo ) * DOOR_COUNT_MAX );

	// clear flags
	m_clearFlags.xfer( xfer );

	// set flags
	m_setFlags.xfer( xfer );

	// flags dirty
	xfer->xferBool( &m_flagsDirty );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void ProductionUpdate::loadPostProcess()
{

	// extend base class
	UpdateModule::loadPostProcess();

}
